#include <iostream>
#include <string>
#include <vector>
#include <sstream>
#include <fstream>
#include <cmath>
#include <iomanip>

#include "httplib.h"          // 用于创建 Web 服务和发送 HTTP 请求
#include "nlohmann/json.hpp"  // 用于解析和生成 JSON 数据

using json = nlohmann::json;

// 全局配置
const std::string SERVER_AK = "";
const std::string BROWSER_AK = "";

/**
 * @brief 将地址文本转换为经纬度坐标 (请求百度地理编码 API)
 */
bool get_coordinate(const std::string& address, double& lng, double& lat) {
    httplib::Client cli("api.map.baidu.com");
    
    std::stringstream path_ss;
    path_ss << "/geocoding/v3/?address=" << httplib::encode_uri(address) 
            << "&output=json&ak=" << SERVER_AK;
    
    // 发送 GET 请求
    if (auto res = cli.Get(path_ss.str().c_str())) {
        if (res->status == 200) {
            try {
                // 解析 API 返回的 JSON 数据
                json j = json::parse(res->body);
                if (j.contains("status") && j["status"] == 0) {
                    lng = j["result"]["location"]["lng"];
                    lat = j["result"]["location"]["lat"];
                    return true;
                }
            } catch (const json::parse_error& e) {
                std::cerr << "Geocoding JSON parse error: " << e.what() << std::endl;
            }
        }
    }
    return false;
}

/**
 * @brief 提供前端页面
 */
void send_index_html(httplib::Response& res) {
    std::string html_template = R"html(
    <!DOCTYPE html>
    <html>
    <head>
        <meta charset="UTF-8">
        <title>实时路径规划系统</title>
        <style>
            body, html { margin: 0; padding: 0; height: 100%; font-family: "微软雅黑"; }
            #container { display: flex; height: 100%; }
            #sidebar { width: 300px; padding: 20px; background: #f8f9fa; box-shadow: 2px 0 5px rgba(0,0,0,0.1); z-index: 999; }
            #map { flex: 1; height: 100%; }
            input { width: 100%; padding: 10px; margin-bottom: 10px; border: 1px solid #ddd; border-radius: 4px; box-sizing: border-box; }
            button { width: 100%; padding: 10px; background: #4e6ef2; color: white; border: none; border-radius: 4px; cursor: pointer; }
            button:hover { background: #3359d8; }
            .result-info { margin-top: 20px; font-size: 14px; color: #333; line-height: 1.6; }
            .loading { color: #666; font-style: italic; display: none; }
        </style>
        <script src="https://api.map.baidu.com/api?v=3.0&ak={{BROWSER_AK}}"></script>
    </head>
    <body>
        <div id="container">
            <div id="sidebar">
                <h3>🚗 路径规划 (V2) - C++ Backend</h3>
                <input type="text" id="start" placeholder="请输入起点 (如: 北京站)" value="北京站">
                <input type="text" id="end" placeholder="请输入终点 (如: 百度科技园)" value="百度科技园">
                <button onclick="planRoute()">开始规划</button>
                <div id="loading" class="loading">正在计算路线...</div>
                <div id="result" class="result-info"></div>
            </div>
            <div id="map"></div>
        </div>
        <script>
            var map = new BMap.Map("map");
            map.centerAndZoom(new BMap.Point(116.404, 39.915), 11);
            map.enableScrollWheelZoom(true);
            function planRoute() {
                var start = document.getElementById("start").value;
                var end = document.getElementById("end").value;
                var resultDiv = document.getElementById("result");
                var loadingDiv = document.getElementById("loading");
                if(!start || !end) { alert("请输入起点和终点"); return; }
                map.clearOverlays();
                resultDiv.innerHTML = "";
                loadingDiv.style.display = "block";
                fetch('/api/plan?start=' + encodeURIComponent(start) + '&end=' + encodeURIComponent(end))
                    .then(response => response.json())
                    .then(data => {
                        loadingDiv.style.display = "none";
                        if(data.status !== 0) {
                            resultDiv.innerHTML = "<span style='color:red'>规划失败: " + data.message + "</span>";
                            return;
                        }
                        resultDiv.innerHTML = "<b>总距离:</b> " + data.distance + " 公里<br>" +
                                              "<b>预计耗时:</b> " + data.duration + " 分钟<br><hr>" +
                                              "<b>主要路段:</b><br>" + data.steps_desc;
                        var points = data.path.map(p => new BMap.Point(p[0], p[1]));
                        var polyline = new BMap.Polyline(points, { strokeColor: "#4e6ef2", strokeWeight: 6, strokeOpacity: 0.8 });
                        map.addOverlay(polyline);
                        var startPt = new BMap.Point(data.start_point[0], data.start_point[1]);
                        var endPt = new BMap.Point(data.end_point[0], data.end_point[1]);
                        var startMarker = new BMap.Marker(startPt);
                        var endMarker = new BMap.Marker(endPt);
                        map.addOverlay(startMarker);
                        map.addOverlay(endMarker);
                        map.setViewport(points);
                    })
                    .catch(err => {
                        loadingDiv.style.display = "none";
                        console.error(err);
                        alert("请求后端出错");
                    });
            }
        </script>
    </body>
    </html>
    )html";

    std::string placeholder = "{{BROWSER_AK}}";
    size_t pos = html_template.find(placeholder);
    if (pos != std::string::npos) {
        html_template.replace(pos, placeholder.length(), BROWSER_AK);
    }

    res.set_content(html_template, "text/html; charset=UTF-8");
}

/**
 * @brief 处理路径规划 API 请求
 */
void plan_route_api(const httplib::Request& req, httplib::Response& res) {
    // 从前端请求中获取起点和终点
    std::string start_addr = req.get_param_value("start");
    std::string end_addr = req.get_param_value("end");

    // 1. 将地址转换为坐标
    double s_lng, s_lat, e_lng, e_lat;
    if (!get_coordinate(start_addr, s_lng, s_lat) || !get_coordinate(end_addr, e_lng, e_lat)) {
        json result = {{"status", 1}, {"message", "地址解析失败，请输入更具体的地址"}};
        res.set_content(result.dump(), "application/json; charset=UTF-8");
        return;
    }

    // 2. 请求百度地图路径规划 API
    std::stringstream origin_ss, dest_ss;
    origin_ss << std::fixed << std::setprecision(6) << s_lat << "," << s_lng;
    dest_ss << std::fixed << std::setprecision(6) << e_lat << "," << e_lng;

    httplib::Client cli("api.map.baidu.com");
    std::stringstream path_ss;
    path_ss << "/direction/v2/driving?origin=" << origin_ss.str()
            << "&destination=" << dest_ss.str()
            << "&ak=" << SERVER_AK << "&output=json";
    
    httplib::Headers headers = {{ "User-Agent", "Mozilla/5.0" }};

    // 3. 发送请求并处理响应
    if (auto api_res = cli.Get(path_ss.str().c_str(), headers)) {
        if (api_res->status == 200) {
            try {
                json j = json::parse(api_res->body);
                if (j["status"] != 0) {
                    res.set_content(j.dump(), "application/json; charset=UTF-8");
                    return;
                }

                // 4. 提取和处理路径规划结果
                auto route = j["result"]["routes"][0];
                json path_points = json::array();
                path_points.push_back({s_lng, s_lat});

                std::string steps_desc;
                for (const auto& step : route["steps"]) {
                    if (step.contains("path")) {
                        std::string step_path = step["path"];
                        std::string pair;
                        std::stringstream ss(step_path);
                        while (std::getline(ss, pair, ';')) {
                            size_t comma_pos = pair.find(',');
                            if (comma_pos != std::string::npos) {
                                double lng = std::stod(pair.substr(0, comma_pos));
                                double lat = std::stod(pair.substr(comma_pos + 1));
                                path_points.push_back({lng, lat});
                            }
                        }
                    }
                    if (step.contains("road_name")) {
                        std::string road_name = step["road_name"];
                        if (!road_name.empty() && road_name != "无名路") {
                            steps_desc += "🚗 沿 " + road_name + " 行驶<br>";
                        }
                    }
                }
                path_points.push_back({e_lng, e_lat});

                // 5. 构建返回给前端的 JSON 结果
                json result = {
                    {"status", 0},
                    {"distance", std::round(route["distance"].get<double>() / 1000 * 100) / 100.0},
                    {"duration", std::round(route["duration"].get<double>() / 60)},
                    {"path", path_points},
                    {"start_point", {s_lng, s_lat}},
                    {"end_point", {e_lng, e_lat}},
                    {"steps_desc", steps_desc.length() > 200 ? steps_desc.substr(0, 200) + "..." : steps_desc}
                };
                res.set_content(result.dump(), "application/json; charset=UTF-8");

            } catch (const json::parse_error& e) {
                json result = {{"status", 500}, {"message", "API response parse error"}};
                res.set_content(result.dump(), "application/json; charset=UTF-8");
            }
        }
    } else {
        json result = {{"status", 500}, {"message", "Failed to connect to Baidu API"}};
        res.set_content(result.dump(), "application/json; charset=UTF-8");
    }
}

int main() {
    httplib::Server svr;

    // 设置主页路由，接受浏览器访问
    svr.Get("/", [](const httplib::Request&, httplib::Response& res) {
        send_index_html(res);
    });

    // 设置 API 路由，接受前端的异步请求
    svr.Get("/api/plan", [](const httplib::Request& req, httplib::Response& res) {
        plan_route_api(req, res);
    });

    // 启动服务器，开始监听请求
    std::cout << "启动 C++ 服务器..." << std::endl;
    std::cout << "请在浏览器访问: http://127.0.0.1:5000" << std::endl;
    svr.listen("127.0.0.1", 5000);

    return 0;
}
