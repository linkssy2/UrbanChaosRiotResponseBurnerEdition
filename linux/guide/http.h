#pragma once
#include "xbe_online_guide.h"
#include <curl/curl.h>
#include <memory>
#include <string_view>

namespace trial_online {
namespace linux_http {
// Keep the bearer header on the API that issued the request. Device approval
// never uses it, and only title service requests go to the alternate host.
inline const char* Host(std::string_view verb, std::string_view path, const std::string& token) {
    if (path.size() > 1024 || path.find_first_of("\\#") != path.npos ||
        std::any_of(path.begin(), path.end(), [](unsigned char c){return c < 33 || c > 126;}))
        return nullptr;
    if (verb == "POST" && (path == "/api/xbl/device/start" || path == "/api/xbl/device/poll"))
        return token.empty() ? "https://xb.live" : nullptr;
    if (!HeaderToken(token)) return nullptr;
    if (verb == "POST") {
        if (path == "/api/v1/provision" || path == "/api/v1/xrevive/coop/host" ||
            path == "/api/v1/xrevive/coop/join" || path == "/api/v1/xrevive/coop/invites")
            return "https://online.xb.live";
        if (path == "/api/xbl/messages" || path == "/api/xbl/messages/read" ||
            path == "/api/xbl/friends/request" || path == "/api/xbl/friends/respond")
            return "https://xb.live";
    }
    if (verb == "GET") {
        if (path == "/api/xbl/messageable-friends" || path == "/api/xbl/friends/requests" ||
            path == "/api/xbl/messages/conversations" || path == "/api/xbl/invites" ||
            path.starts_with("/api/xbl/messages/thread?with=")) return "https://xb.live";
        constexpr std::string_view prefix = "/api/profile/", suffix = "/achievements";
        if (path.starts_with(prefix) && path.ends_with(suffix) && path.size() > prefix.size()+suffix.size()) {
            auto user = path.substr(prefix.size(), path.size()-prefix.size()-suffix.size());
            if (user.find_first_of("/?") == user.npos && user != "." && user != "..") return "https://xb.live";
        }
    }
    return nullptr;
}

struct Response {
    static constexpr size_t limit = 256 * 1024;
    std::string text;
    static size_t Append(char* ptr, size_t size, size_t count, void* data) noexcept {
        auto& text = static_cast<Response*>(data)->text;
        if (!size || count > (limit - text.size()) / size) return 0;
        try { text.append(ptr, count * size); } catch (...) { return 0; }
        return count * size;
    }
    Json Parse(long status) const {
        if (status < 200 || status >= 300)
            throw Failure(status, status == 429 ? "XB Online is busy. Wait before retrying." :
                status == 403 ? "XB Online declined this action. Check your account or friendship on xb.live." :
                "XB Online request failed. Please retry.");
        if (text.empty()) return Json::object();
        auto result = Json::parse(text,nullptr,false);
        if (!result.is_object()) throw Failure(0,"Invalid server response.");
        return result;
    }
};
}

inline Json Http(const char* method, const std::string& path, const Json& body, const std::string& token) {
    const auto* host = linux_http::Host(method,path,token);
    if (!host) throw Failure(0,"Invalid online request.");
    static const auto init = curl_global_init(CURL_GLOBAL_DEFAULT);
    if (init != CURLE_OK) throw Failure(0,"Cannot initialize online connection.");
    const auto url = host + path;
    const bool post = std::string_view(method) == "POST";
    const auto payload = post ? body.dump() : std::string{};
    linux_http::Response response;
    std::unique_ptr<curl_slist,decltype(&curl_slist_free_all)> headers(nullptr,curl_slist_free_all);
    auto add = [&](const std::string& header) {
        auto* next = curl_slist_append(headers.get(),header.c_str());
        if (!next) throw Failure(0,"Cannot prepare online request.");
        headers.release();
        headers.reset(next);
    };
    add("Content-Type: application/json");
    add("Accept: application/json");
    if (!token.empty()) add("X-Session-Key: " + token);
    std::unique_ptr<CURL,decltype(&curl_easy_cleanup)> handle(curl_easy_init(),curl_easy_cleanup);
    if (!handle) throw Failure(0,"Cannot connect to XB Online.");
    auto set = [&](CURLoption key, auto value) {
        if (curl_easy_setopt(handle.get(),key,value) != CURLE_OK) throw Failure(0,"Cannot secure online request.");
    };
    set(CURLOPT_URL,url.c_str());
    set(CURLOPT_USERAGENT,"BurnerEdition/Linux");
    set(CURLOPT_NOSIGNAL,1L);
    set(CURLOPT_CONNECTTIMEOUT_MS,3000L);
    set(CURLOPT_TIMEOUT_MS,10000L);
    set(CURLOPT_FOLLOWLOCATION,0L);
    set(CURLOPT_SSL_VERIFYPEER,1L);
    set(CURLOPT_SSL_VERIFYHOST,2L);
    set(CURLOPT_HTTPHEADER,headers.get());
    set(CURLOPT_WRITEFUNCTION,linux_http::Response::Append);
    set(CURLOPT_WRITEDATA,&response);
    if (post) {
        set(CURLOPT_POSTFIELDS,payload.c_str());
        set(CURLOPT_POSTFIELDSIZE,long(payload.size()));
    }
    long status = 0;
    if (curl_easy_perform(handle.get()) != CURLE_OK ||
        curl_easy_getinfo(handle.get(),CURLINFO_RESPONSE_CODE,&status) != CURLE_OK)
        throw Failure(0,"Connection failed. Retry when online. A sent message may already have arrived.");
    return response.Parse(status);
}
}
