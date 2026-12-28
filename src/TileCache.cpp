#include "TileCache.h"
#include "Http.h"
#include <fstream>
#include <filesystem>
#include <sstream>
#include <iomanip>
#include <chrono>
#include <thread>
#include <cmath>
#include <vector>

// continent coordinate → tile index at zoom level z
// GW2 continent coords span 0..32768 at the base level.
void TileCache::TileXY(int z, float cx, float cy, int& tx, int& ty) {
    float span = 32768.0f / (float)(1 << z);
    tx = (int)floorf(cx / span);
    ty = (int)floorf(cy / span);
}

std::string TileCache::TileId(int z, int x, int y) const {
    return "RRTILE_" + std::to_string(z) + "_" + std::to_string(x) + "_" + std::to_string(y);
}

std::string TileCache::TilePath(int z, int x, int y) const {
    return m_dataDir + "/" + std::to_string(z) + "_" + std::to_string(x) + "_" + std::to_string(y) + ".jpg";
}

void TileCache::Init(AddonAPI_t* api, const std::string& dataDir) {
    m_api     = api;
    m_dataDir = dataDir + "/map_tiles";
    try { std::filesystem::create_directories(m_dataDir); } catch (...) {}

    m_running = true;
    m_worker  = std::thread(&TileCache::DownloadWorker, this);
}

void TileCache::Shutdown() {
    {
        std::lock_guard<std::mutex> lk(m_dlMu);
        m_running = false;
    }
    m_dlCv.notify_all();
    if (m_worker.joinable()) m_worker.join();
}

void TileCache::ProcessReadyQueue() {
    std::lock_guard<std::mutex> lk(m_readyMu);
    while (!m_readyQueue.empty()) {
        m_onDisk[m_readyQueue.front()] = true;
        m_readyQueue.pop();
    }
}

Texture_t* TileCache::GetTile(int z, int x, int y) {
    TileKey key{z, x, y};

    // Already have a loaded texture?
    auto texIt = m_textures.find(key);
    if (texIt != m_textures.end()) return texIt->second;

    // File confirmed on disk (from ProcessReadyQueue or prior check)?
    if (m_onDisk.count(key) && m_onDisk[key]) {
        std::string path = TilePath(z, x, y);
        std::string id   = TileId(z, x, y);
        Texture_t* tex   = m_api->Textures_GetOrCreateFromFile(id.c_str(), path.c_str());
        if (tex) {
            m_textures[key] = tex;
            return tex;
        }
        // File may have been deleted; reset so we re-download
        m_onDisk[key]    = false;
        m_requested[key] = false;
    }

    // Not yet requested — check disk first, then enqueue download
    if (!m_requested.count(key) || !m_requested[key]) {
        m_requested[key] = true;
        std::string path = TilePath(z, x, y);
        if (std::filesystem::exists(path)) {
            m_onDisk[key] = true;
            // Next call will hit the m_onDisk branch above
        } else {
            {
                std::lock_guard<std::mutex> lk(m_dlMu);
                m_dlQueue.push(key);
            }
            m_dlCv.notify_one();
        }
    }

    return nullptr;
}

void TileCache::PrefetchView(int z, float minX, float minY, float maxX, float maxY) {
    int txMin, tyMin, txMax, tyMax;
    TileXY(z, minX, minY, txMin, tyMin);
    TileXY(z, maxX, maxY, txMax, tyMax);
    if (txMin > txMax) std::swap(txMin, txMax);
    if (tyMin > tyMax) std::swap(tyMin, tyMax);
    int maxTile = (1 << z) - 1;
    txMin = std::max(txMin, 0); tyMin = std::max(tyMin, 0);
    txMax = std::min(txMax, maxTile); tyMax = std::min(tyMax, maxTile);

    std::vector<TileKey> toEnqueue;
    for (int tx = txMin; tx <= txMax; ++tx) {
        for (int ty = tyMin; ty <= tyMax; ++ty) {
            TileKey key{z, tx, ty};
            if (m_requested.count(key) && m_requested[key]) continue;
            m_requested[key] = true;
            if (std::filesystem::exists(TilePath(z, tx, ty)))
                m_onDisk[key] = true;
            else
                toEnqueue.push_back(key);
        }
    }
    if (!toEnqueue.empty()) {
        std::lock_guard<std::mutex> lk(m_dlMu);
        for (auto& k : toEnqueue) m_dlQueue.push(k);
        m_dlCv.notify_all();
    }
}

void TileCache::DownloadWorker() {
    while (true) {
        TileKey key;
        {
            std::unique_lock<std::mutex> lk(m_dlMu);
            m_dlCv.wait(lk, [this]{ return !m_dlQueue.empty() || !m_running; });
            if (!m_running) break;
            key = m_dlQueue.front();
            m_dlQueue.pop();
        }

        if (DownloadTile(key)) {
            std::lock_guard<std::mutex> lk(m_readyMu);
            m_readyQueue.push(key);
        }

        // Rate-limit gap — use wait_for so Shutdown() wakes us immediately.
        {
            std::unique_lock<std::mutex> lk(m_dlMu);
            m_dlCv.wait_for(lk, std::chrono::milliseconds(100),
                            [this]{ return !m_running; });
            if (!m_running) break;
        }
    }
}

bool TileCache::DownloadTile(const TileKey& key) {
    if (!m_running) return false;

    // Continent 1 (PvE Tyria), floor 1.
    std::string urlPath = "/1/1/" + std::to_string(key.z) + "/" +
                          std::to_string(key.x) + "/" +
                          std::to_string(key.y) + ".jpg";
    std::string url = "https://tiles.guildwars2.com" + urlPath;

    const Http::Response resp = Http::Get(url);
    if (!resp.Ok()) return false;
    const std::string& data = resp.body;

    std::string diskPath = TilePath(key.z, key.x, key.y);
    std::ofstream out(diskPath, std::ios::binary | std::ios::trunc);
    if (!out.is_open()) return false;
    out.write(data.data(), (std::streamsize)data.size());
    return out.good();
}
