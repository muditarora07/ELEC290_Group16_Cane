// Sends text-only Telegram messages (CLAUDE.md 5.6, D-9) from its own thread, so a slow network never
// stalls fall detection. Each message is retried every 5 s until delivered (RTM-11). It also checks the
// network every check_s seconds and reports the result.
//
// It runs the `curl` program (installed on Raspberry Pi OS) rather than linking libcurl, and passes the
// URL with the bot token through curl's stdin (`-K -`), so the token never shows up in `ps` or the log.
#pragma once
#include <condition_variable>
#include <deque>
#include <functional>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

class TelegramNotifier {
public:
    using NetworkListener = std::function<void(bool ok)>;

    TelegramNotifier(std::string token, std::vector<std::string> chat_ids, int check_s, NetworkListener on_network)
        : token_(std::move(token)), chats_(std::move(chat_ids)), check_s_(check_s), on_network_(std::move(on_network)) {}
    ~TelegramNotifier() { stop(); }

    bool configured() const { return !token_.empty() && !chats_.empty(); }
    void start();
    void stop();
    void send(std::string text);  // queued; returns at once

private:
    struct Pending {
        std::string text;
        std::vector<std::string> chats_left;  // so a retry doesn't repeat it to chats that already got it
    };
    void run();
    bool post(const std::string& chat, const std::string& text, int& curl_exit) const;
    static bool network_up();

    std::string token_;
    std::vector<std::string> chats_;
    int check_s_;
    NetworkListener on_network_;
    std::mutex m_;
    std::condition_variable cv_;
    std::deque<Pending> queue_;
    bool stop_ = false;
    std::thread thread_;
};
