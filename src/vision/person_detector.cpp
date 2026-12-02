#include "person_detector.h"

#include <algorithm>
#include <cmath>

#include <opencv2/dnn.hpp>
#include <opencv2/imgproc.hpp>
#include <opencv2/objdetect.hpp>

namespace {
// NanoDet-Plus as exported in opencv_zoo (models/object_detection_nanodet): fixed 416x416 input, 3 output
// levels (strides 8/16/32), each a pair of (cells x 80 class scores) and (cells x 4 sides x 8 bins).
constexpr int NANO_SIZE = 416;
constexpr int NANO_CLASSES = 80;
constexpr int NANO_BINS = 8;  // reg_max + 1
constexpr int NANO_STRIDES[3] = {8, 16, 32};
}  // namespace

struct PersonDetector::Impl {
    cv::CascadeClassifier cascade;
    cv::HOGDescriptor hog;
    cv::dnn::Net net;
    std::vector<std::string> outputs;
};

bool PersonDetector::init(const DetectorConfig& c) {
    c_ = c;
    impl_ = std::make_shared<Impl>();
    if (c.type == "nanodet") {
        try {
            impl_->net = cv::dnn::readNet(c.model);
        } catch (const cv::Exception&) {
            error_ = "can't load model " + c.model + " (see CLAUDE.md 11 for the download)";
            return false;
        }
        if (impl_->net.empty()) {
            error_ = "can't load model " + c.model;
            return false;
        }
        impl_->outputs = impl_->net.getUnconnectedOutLayersNames();
        return true;
    }
    if (c.type == "hog") {
        impl_->hog.setSVMDetector(cv::HOGDescriptor::getDefaultPeopleDetector());
        return true;
    }
    if (c.type != "face" && c.type != "upperbody" && c.type != "cascade") {
        error_ = "unknown vision.detector '" + c.type + "' (use nanodet, face, upperbody or hog)";
        return false;
    }
    if (!impl_->cascade.load(c.cascade)) {
        error_ = "can't load cascade " + c.cascade + " (sudo apt install opencv-data)";
        return false;
    }
    return true;
}

std::vector<Box> PersonDetector::detect(const cv::Mat& bgr) {
    if (c_.type == "nanodet") return detect_nanodet(bgr);
    cv::Mat gray;
    cv::cvtColor(bgr, gray, cv::COLOR_BGR2GRAY);
    std::vector<cv::Rect> found;
    if (c_.type == "hog") {
        impl_->hog.detectMultiScale(gray, found, 0, cv::Size(8, 8), cv::Size(), c_.scale);
    } else {
        cv::equalizeHist(gray, gray);  // helps the cascade in dim or backlit scenes (RTM-4 lighting)
        impl_->cascade.detectMultiScale(gray, found, c_.scale, c_.min_neighbors, 0,
                                        cv::Size(c_.min_size_px, c_.min_size_px));
    }
    std::vector<Box> out;
    out.reserve(found.size());
    for (const auto& r : found) out.push_back({r.x, r.y, r.width, r.height});
    return out;
}

// Pre- and post-processing follow opencv_zoo's nanodet.py and demo.py: RGB, letterbox to 416x416,
// normalise with their mean/std, decode each cell's distance bins, then non-maximum suppression.
std::vector<Box> PersonDetector::detect_nanodet(const cv::Mat& bgr) {
    const int S = NANO_SIZE;
    const int newh = static_cast<int>(S * static_cast<double>(bgr.rows) / bgr.cols);
    const int pad = (S - newh) / 2;
    cv::Mat img;
    cv::cvtColor(bgr, img, cv::COLOR_BGR2RGB);
    cv::resize(img, img, cv::Size(S, newh), 0, 0, cv::INTER_AREA);
    cv::copyMakeBorder(img, img, pad, S - newh - pad, 0, 0, cv::BORDER_CONSTANT, cv::Scalar(0, 0, 0));
    img.convertTo(img, CV_32FC3);
    cv::subtract(img, cv::Scalar(103.53, 116.28, 123.675), img);
    cv::divide(img, cv::Scalar(57.375, 57.12, 58.395), img);
    impl_->net.setInput(cv::dnn::blobFromImage(img));
    std::vector<cv::Mat> outs;
    impl_->net.forward(outs, impl_->outputs);

    std::vector<cv::Rect> boxes;
    std::vector<float> scores;
    std::vector<int> ids;
    for (int l = 0; l < static_cast<int>(outs.size()) / 2 && l < 3; ++l) {
        const int stride = NANO_STRIDES[l];
        const int cells = outs[2 * l].size[1];
        const cv::Mat cls(cells, NANO_CLASSES, CV_32F, outs[2 * l].ptr<float>());
        const cv::Mat reg(cells, 4 * NANO_BINS, CV_32F, outs[2 * l + 1].ptr<float>());
        const int fw = S / stride;
        for (int i = 0; i < cells; ++i) {
            cv::Point best_cls;
            double best = 0;
            cv::minMaxLoc(cls.row(i), nullptr, &best, nullptr, &best_cls);
            if (best < c_.min_score) continue;
            float d[4];  // distances to left, top, right, bottom: softmax-weighted mean of the bins
            for (int k = 0; k < 4; ++k) {
                const float* p = reg.ptr<float>(i) + k * NANO_BINS;
                const float m = *std::max_element(p, p + NANO_BINS);
                float sum = 0, mean = 0;
                for (int q = 0; q < NANO_BINS; ++q) {
                    const float e = std::exp(p[q] - m);
                    sum += e;
                    mean += e * q;
                }
                d[k] = mean / sum * stride;
            }
            const float cx = (i % fw) * stride + 0.5f * (stride - 1);
            const float cy = (i / fw) * stride + 0.5f * (stride - 1);
            boxes.emplace_back(cv::Point(static_cast<int>(cx - d[0]), static_cast<int>(cy - d[1])),
                               cv::Point(static_cast<int>(cx + d[2]), static_cast<int>(cy + d[3])));
            scores.push_back(static_cast<float>(best));
            ids.push_back(best_cls.x);
        }
    }
    std::vector<int> keep;
    cv::dnn::NMSBoxes(boxes, scores, c_.min_score, 0.6f, keep);

    // Undo the letterbox so boxes are in camera pixels, clipped to the frame.
    const double sx = static_cast<double>(bgr.cols) / S, sy = static_cast<double>(bgr.rows) / newh;
    std::vector<Box> out;
    for (int k : keep) {
        const cv::Rect& r = boxes[k];
        const int x1 = std::clamp(static_cast<int>(r.x * sx), 0, bgr.cols);
        const int y1 = std::clamp(static_cast<int>((r.y - pad) * sy), 0, bgr.rows);
        const int x2 = std::clamp(static_cast<int>((r.x + r.width) * sx), 0, bgr.cols);
        const int y2 = std::clamp(static_cast<int>((r.y + r.height - pad) * sy), 0, bgr.rows);
        if (x2 <= x1 || y2 <= y1) continue;
        Box b{x1, y1, x2 - x1, y2 - y1};
        b.cls = ids[k];
        out.push_back(b);
    }
    return out;
}
