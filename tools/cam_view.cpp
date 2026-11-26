// BENCH TESTING ONLY. Never part of the cane program (CLAUDE.md D-12 exception agreed for testing).
//   ./build/cam_view                  live view at http://smartcane.local:8080 (open in a browser on the same Wi-Fi)
//   ./build/cam_view --save snap.jpg  saves one picture to a file
// Options: --vga for 640x480 (default 320x240), --hz N to set the SPI clock (default 4000000).
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "drivers/camera_arducam.h"

namespace {

bool send_all(int fd, const void* data, size_t len) {
    const char* p = static_cast<const char*>(data);
    while (len > 0) {
        ssize_t n = send(fd, p, len, MSG_NOSIGNAL);  // NOSIGNAL: a closed browser tab must not kill the program
        if (n <= 0) return false;
        p += n;
        len -= static_cast<size_t>(n);
    }
    return true;
}

int save_one(ArduCam& cam, const char* path) {
    std::vector<uint8_t> jpeg;
    if (!cam.capture(jpeg)) return 1;
    FILE* f = std::fopen(path, "wb");
    if (!f || std::fwrite(jpeg.data(), 1, jpeg.size(), f) != jpeg.size()) {
        std::perror("cam_view: write");
        if (f) std::fclose(f);
        return 1;
    }
    std::fclose(f);
    std::printf("Saved %zu bytes to %s\n", jpeg.size(), path);
    return 0;
}

int serve_live(ArduCam& cam, int port) {
    int srv = socket(AF_INET, SOCK_STREAM, 0);
    int yes = 1;
    setsockopt(srv, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));
    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (srv < 0 || bind(srv, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0 || listen(srv, 1) < 0) {
        std::perror("cam_view: listen");
        return 1;
    }
    std::printf("Live view: open http://smartcane.local:%d in a browser (Ctrl+C to stop)\n", port);

    const char* header =
        "HTTP/1.0 200 OK\r\n"
        "Cache-Control: no-cache\r\n"
        "Content-Type: multipart/x-mixed-replace; boundary=frame\r\n\r\n";
    std::vector<uint8_t> jpeg;
    while (true) {
        int client = accept(srv, nullptr, nullptr);
        if (client < 0) continue;
        char req[1024];
        if (recv(client, req, sizeof(req), 0) <= 0 || !send_all(client, header, std::strlen(header))) {
            close(client);
            continue;
        }
        std::printf("Viewer connected\n");
        int frames = 0;
        auto t0 = std::chrono::steady_clock::now();
        while (true) {  // frames are only taken while someone is watching, and never touch the disk
            if (!cam.capture(jpeg)) {
                usleep(200000);  // don't spin when frames keep failing
                continue;
            }
            std::string part = "--frame\r\nContent-Type: image/jpeg\r\nContent-Length: " +
                               std::to_string(jpeg.size()) + "\r\n\r\n";
            if (!send_all(client, part.data(), part.size()) || !send_all(client, jpeg.data(), jpeg.size()) ||
                !send_all(client, "\r\n", 2))
                break;
            if (++frames % 10 == 0) {
                double s = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
                std::printf("%.1f fps, last frame %zu bytes\n", frames / s, jpeg.size());
            }
        }
        close(client);
        std::printf("Viewer disconnected\n");
    }
}

}  // namespace

int main(int argc, char** argv) {
    bool vga = false;
    uint32_t hz = 4000000;
    const char* save_path = nullptr;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--vga") vga = true;
        else if (a == "--hz" && i + 1 < argc) hz = static_cast<uint32_t>(std::strtoul(argv[++i], nullptr, 10));
        else if (a == "--save" && i + 1 < argc) save_path = argv[++i];
        else {
            std::fprintf(stderr, "usage: cam_view [--vga] [--hz N] [--save file.jpg]\n");
            return 2;
        }
    }

    ArduCam cam;
    std::printf("Setting up camera (%s, SPI %u Hz)...\n", vga ? "640x480" : "320x240", hz);
    if (!cam.init(hz, vga)) return 1;
    return save_path ? save_one(cam, save_path) : serve_live(cam, 8080);
}
