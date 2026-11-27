#include "telegram_notifier.h"

#include <sys/wait.h>

#include <chrono>
#include <cstdio>

#include "util/log.h"

namespace {
constexpr int RETRY_S = 5;  // CLAUDE.md 5.4

// Quote a value for a curl config file: backslash-escape \ and ", and write newlines as \n.
std::string curl_quote(const std::string& s) {
    std::string out = "\"";
    for (char c : s) {
        if (c == '\\' || c == '"') out += '\\';
        if (c == '\n') {
            out += "\\n";
            continue;
        }
        out += c;
    }
    return out + "\"";
}

int exit_code(int status) { return (status != -1 && WIFEXITED(status)) ? WEXITSTATUS(status) : -1; }
}  // namespace

void TelegramNotifier::start() {
    std::lock_guard<std::mutex> lock(m_);
    if (thread_.joinable()) return;
    stop_ = false;
    thread_ = std::thread(&TelegramNotifier::run, this);
}

void TelegramNotifier::stop() {
    {
        std::lock_guard<std::mutex> lock(m_);
        stop_ = true;
    }
    cv_.notify_all();
    if (thread_.joinable()) thread_.join();
}

void TelegramNotifier::send(std::string text) {
    if (!configured()) {
        log_line("TELEGRAM not configured (telegram.token / telegram.chat_ids), message dropped: %s", text.c_str());
        return;
    }
    {
        std::lock_guard<std::mutex> lock(m_);
        queue_.push_back({std::move(text), chats_});
    }
    cv_.notify_all();
}

bool TelegramNotifier::post(const std::string& chat, const std::string& text, int& curl_exit) const {
    // -f: HTTP errors (bad token, bad chat id) count as failures. -m 5: 5 s timeout (CLAUDE.md 5.6).
    FILE* p = popen("curl -sS -f -m 5 -o /dev/null -K - 2>&1", "w");
    if (!p) {
        curl_exit = -1;
        return false;
    }
    std::fprintf(p, "url = %s\n", curl_quote("https://api.telegram.org/bot" + token_ + "/sendMessage").c_str());
    std::fprintf(p, "data-urlencode = %s\n", curl_quote("chat_id=" + chat).c_str());
    std::fprintf(p, "data-urlencode = %s\n", curl_quote("text=" + text).c_str());
    curl_exit = exit_code(pclose(p));
    return curl_exit == 0;
}

bool TelegramNotifier::network_up() {
    // Any HTTPS answer from Telegram means Wi-Fi, DNS and the route all work. No token is sent.
    return exit_code(system("curl -s -m 5 -o /dev/null https://api.telegram.org >/dev/null 2>&1")) == 0;
}

void TelegramNotifier::run() {
    using Clock = std::chrono::steady_clock;
    auto next_check = Clock::now();  // check once at boot
    std::unique_lock<std::mutex> lock(m_);
    while (!stop_) {
        if (!queue_.empty()) {
            Pending msg = queue_.front();
            lock.unlock();
            int code = 0;
            std::vector<std::string> left;
            for (const auto& chat : msg.chats_left) {
                if (post(chat, msg.text, code)) log_line("TELEGRAM delivered chat=%s", chat.c_str());
                else {
                    // curl exit codes: 6/7/28 = no network or timeout, 22 = Telegram refused (check token/chat id)
                    log_line("TELEGRAM send failed chat=%s curl_exit=%d, retry in %d s", chat.c_str(), code, RETRY_S);
                    left.push_back(chat);
                }
            }
            if (on_network_ && !left.empty()) on_network_(false);
            lock.lock();
            if (left.empty()) queue_.pop_front();
            else {
                queue_.front().chats_left = left;
                cv_.wait_for(lock, std::chrono::seconds(RETRY_S), [&] { return stop_; });
            }
            continue;
        }
        if (check_s_ > 0 && Clock::now() >= next_check) {
            lock.unlock();
            const bool ok = network_up();
            if (on_network_) on_network_(ok);
            lock.lock();
            next_check = Clock::now() + std::chrono::seconds(check_s_);
        }
        if (check_s_ > 0) cv_.wait_until(lock, next_check, [&] { return stop_ || !queue_.empty(); });
        else cv_.wait(lock, [&] { return stop_ || !queue_.empty(); });
    }
}
