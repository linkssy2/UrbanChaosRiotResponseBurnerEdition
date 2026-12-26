#pragma once
#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <curl/curl.h>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>
#include "xbe_online_ethernet.h"

namespace trial_guest_net {
inline uint64_t Milliseconds() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
}

struct DnsResponse {
    trial_ethernet::Bytes bytes;
    static size_t Write(char* input, size_t size, size_t count, void* object) noexcept {
        auto& result = static_cast<DnsResponse*>(object)->bytes;
        if (!size || count > (1472 - result.size()) / size) return 0;
        try { result.insert(result.end(), input, input + size * count); }
        catch (...) { return 0; }
        return size * count;
    }
};

// Only the binary guest DNS endpoint. No account tokens, redirects or cookies.
inline trial_ethernet::Bytes PostDns(const trial_ethernet::Bytes& query) {
    if (query.size() < 12 || query.size() > 1472 || (query[2] & 0x80)) return {};
    static const auto status = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (status != CURLE_OK) return {};
    using Client = std::unique_ptr<CURL, decltype(&curl_easy_cleanup)>;
    using Headers = std::unique_ptr<curl_slist, decltype(&curl_slist_free_all)>;
    Client client(curl_easy_init(), curl_easy_cleanup);
    Headers headers(curl_slist_append(nullptr, "Content-Type: application/dns-message"), curl_slist_free_all);
    if (!client || !headers || !curl_slist_append(headers.get(), "Accept: application/dns-message")) return {};
    DnsResponse reply;
    CURL* c = client.get();
    long code = 0;
    if (curl_easy_setopt(c, CURLOPT_URL, "https://online.xb.live/api/v1/dns-query") ||
        curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L) ||
        curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L) ||
        curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT_MS, 2000L) ||
        curl_easy_setopt(c, CURLOPT_TIMEOUT_MS, 4000L) ||
        curl_easy_setopt(c, CURLOPT_HTTPHEADER, headers.get()) ||
        curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, long(query.size())) ||
        curl_easy_setopt(c, CURLOPT_POSTFIELDS, reinterpret_cast<const char*>(query.data())) ||
        curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, DnsResponse::Write) ||
        curl_easy_setopt(c, CURLOPT_WRITEDATA, &reply) ||
        curl_easy_perform(c) || curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &code) || code != 200)
        return {};
    return std::move(reply.bytes);
}
}
