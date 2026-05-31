#pragma execution_character_set("utf-8")

#include <xlnt/xlnt.hpp>
#include <iostream>
#include <filesystem>
#include <Windows.h>
#include <vector>
#include <string>
#include <algorithm>
#include <fstream>
#include <sstream>
#include <chrono>
#include <cstring>
#include <climits>
#include <conio.h>
#include <easyx.h>
#include <map>
#include <unordered_map>
#include <iomanip>

using namespace std;

// 全局常量（严格按照赛题定义）
const int PALLET_WIDTH = 440;    // 码垛空间总宽度
const int PALLET_HEIGHT = 140;   // 码垛空间总高度
const int BORDER_MARGIN = 5;     // 边界最小距离
const int ITEM_SPACING = 5;      // 不同抓取物品间最小间距
const int MAX_OVERHANG = 20;     // 最大允许悬空长度
const int MAX_HEIGHT_DIFF = 1;   // 双抓取最大高度差

struct cigarette
{
    std::string name;
    string orderId;
    int width;   // 条烟宽度（对应码垛宽度方向，mm）
    int height;  // 条烟高度（对应码垛高度方向，mm）
};

struct cigaretteInNum
{
    cigarette cigarInfo;
    int orderSeq;    // 订单顺序号
    int itemSeq;     // 来料批次顺序号
    int itemNum;     // 本批次来料数量
    int subItemSeq;  // 批次内序号（1~itemNum）
};

struct oneCatch
{
    int totalwidth;
    int totalheight;
    int catchSeq;
    cigaretteInNum item1;
    cigaretteInNum item2;
    int oneCatchNum;  // 1或2
};

struct placedRect
{
    int leftdownX, leftdownY; // 条烟左下角坐标（码垛坐标系：原点左下角）
    oneCatch item;
};

class package
{
private:
    int nextCatchSeq;
    vector<placedRect> rects;

    bool isWithinBoundary(int leftdownX, int width);
    bool checkWideSpacing(int leftdownX, int width, int baseY);
    int getSupportHeight(int x, int w);
    bool checkOverhang(int x, int w, int baseY);
    bool canPlace(int leftdownX, int width, int height, int& baseY);
    bool bestPlace(int width, int height, int& bestX, int& bestY);

public:
    package() : nextCatchSeq(1) {}

    bool addSingle(const cigaretteInNum& item);
    bool addDouble(const cigaretteInNum& a, const cigaretteInNum& b);

    const vector<placedRect>& getRects() const { return rects; }
    bool empty() const noexcept { return rects.empty(); }
    int getFirstOrderSeq() const {
        return rects.empty() ? -1 : rects[0].item.item1.orderSeq;
    }
    int getCatchCount() const { return nextCatchSeq - 1; }
    int getItemCount() const {
        int count = 0;
        for (const auto& r : rects) count += r.item.oneCatchNum;
        return count;
    }
    void clear() {
        rects.clear();
        nextCatchSeq = 1;
    }
};

bool package::isWithinBoundary(int leftdownX, int width)
{
    return (leftdownX >= BORDER_MARGIN &&
        leftdownX + width <= PALLET_WIDTH - BORDER_MARGIN);
}

// 只检查同一层（baseY相同）的水平间距和重叠
bool package::checkWideSpacing(int leftdownX, int width, int baseY)
{
    for (const auto& r : rects)
    {
        if (r.leftdownY != baseY) continue;

        // 检查是否重叠
        if (leftdownX < r.leftdownX + r.item.totalwidth &&
            leftdownX + width > r.leftdownX)
            return false;

        // 检查间距是否≥ITEM_SPACING
        if (leftdownX + width <= r.leftdownX) {
            if (r.leftdownX - (leftdownX + width) < ITEM_SPACING) return false;
        }
        else if (leftdownX >= r.leftdownX + r.item.totalwidth) {
            if (leftdownX - (r.leftdownX + r.item.totalwidth) < ITEM_SPACING) return false;
        }
    }
    return true;
}

// 获取当前位置(x, w)处的支撑高度（即下方所有重叠物品的最大顶部高度）
int package::getSupportHeight(int x, int w)
{
    int maxHeight = 0;
    for (const auto& r : rects)
    {
        if (x < r.leftdownX + r.item.totalwidth && x + w > r.leftdownX)
        {
            int top = r.leftdownY + r.item.totalheight;
            if (top > maxHeight) maxHeight = top;
        }
    }
    return maxHeight;
}

// 检查悬空是否超过MAX_OVERHANG
bool package::checkOverhang(int x, int w, int baseY)
{
    if (baseY == 0) return true; // 底层无悬空

    int support[PALLET_WIDTH] = { 0 };

    // 标记baseY高度上的所有支撑点
    for (const auto& r : rects)
    {
        if (r.leftdownY + r.item.totalheight == baseY)
        {
            int start = max(r.leftdownX, 0);
            int end = min(r.leftdownX + r.item.totalwidth, PALLET_WIDTH);
            for (int p = start; p < end; ++p)
                support[p] = 1;
        }
    }

    // 计算最大连续悬空长度
    int maxGap = 0;
    int hangingGap = 0;
    for (int p = x; p < x + w; ++p)
    {
        if (p < 0 || p >= PALLET_WIDTH) return false;
        if (support[p] == 0) {
            hangingGap++;
            maxGap = max(maxGap, hangingGap);
        }
        else {
            hangingGap = 0;
        }
    }
    return maxGap <= MAX_OVERHANG;
}

// 检查是否可以在位置leftdownX放置宽度width、高度height的物品
bool package::canPlace(int leftdownX, int width, int height, int& baseY)
{
    // 1. 检查边界
    if (!isWithinBoundary(leftdownX, width)) return false;

    // 2. 计算支撑高度
    baseY = getSupportHeight(leftdownX, width);

    // 3. 检查总高度是否超出码垛空间
    if (baseY + height > PALLET_HEIGHT) return false;

    // 4. 检查同一层的水平间距
    if (!checkWideSpacing(leftdownX, width, baseY)) return false;

    // 5. 检查悬空
    if (!checkOverhang(leftdownX, width, baseY)) return false;

    return true;
}

// 寻找最优放置位置（最低高度优先，高度相同时靠左）
bool package::bestPlace(int width, int height, int& bestX, int& bestBaseY)
{
    bestX = -1; bestBaseY = -1;
    int bestTop = INT_MAX;
    vector<int> candidates;

    // 边界候选
    candidates.push_back(BORDER_MARGIN);
    candidates.push_back(PALLET_WIDTH - BORDER_MARGIN - width);

    // 已有矩形的边界及偏移
    for (const auto& r : rects)
    {
        candidates.push_back(r.leftdownX);
        candidates.push_back(r.leftdownX + r.item.totalwidth);
        candidates.push_back(r.leftdownX - ITEM_SPACING);
        candidates.push_back(r.leftdownX + r.item.totalwidth + ITEM_SPACING);
    }

    // 排序去重
    sort(candidates.begin(), candidates.end());
    auto last = unique(candidates.begin(), candidates.end());
    candidates.erase(last, candidates.end());

    // 遍历所有候选位置
    for (int x : candidates)
    {
        if (x < BORDER_MARGIN || x + width > PALLET_WIDTH - BORDER_MARGIN) continue;

        int baseY;
        if (canPlace(x, width, height, baseY))
        {
            int top = baseY + height;
            if (top < bestTop || (top == bestTop && x < bestX))
            {
                bestTop = top;
                bestX = x;
                bestBaseY = baseY;
            }
        }
    }
    return (bestX != -1);
}

bool package::addSingle(const cigaretteInNum& item)
{
    int bestX, bestBaseY;
    if (!bestPlace(item.cigarInfo.width, item.cigarInfo.height, bestX, bestBaseY))
        return false;

    placedRect rect;
    rect.leftdownX = bestX;
    rect.leftdownY = bestBaseY;
    rect.item.totalwidth = item.cigarInfo.width;
    rect.item.totalheight = item.cigarInfo.height;
    rect.item.item1 = item;
    rect.item.catchSeq = nextCatchSeq++;
    rect.item.oneCatchNum = 1;
    rects.push_back(rect);
    return true;
}

bool package::addDouble(const cigaretteInNum& a, const cigaretteInNum& b)
{
    // 严格检查双抓取条件
    if (abs(a.cigarInfo.height - b.cigarInfo.height) > MAX_HEIGHT_DIFF)
        return false;

    int totalWidth = a.cigarInfo.width + b.cigarInfo.width;
    int totalHeight = max(a.cigarInfo.height, b.cigarInfo.height);

    // 提前检查总宽度是否可能放入空包装
    if (totalWidth > PALLET_WIDTH - 2 * BORDER_MARGIN)
        return false;

    int bestX, bestBaseY;
    if (!bestPlace(totalWidth, totalHeight, bestX, bestBaseY))
        return false;

    placedRect rect;
    rect.leftdownX = bestX;
    rect.leftdownY = bestBaseY;
    rect.item.totalwidth = totalWidth;
    rect.item.totalheight = totalHeight;
    rect.item.item1 = a;
    rect.item.item2 = b;
    rect.item.catchSeq = nextCatchSeq++;
    rect.item.oneCatchNum = 2;
    rects.push_back(rect);
    return true;
}

vector<cigarette> readMaterialData(const string& filePath)
{
    vector<cigarette> result;
    xlnt::workbook wb;

    try {
        wb.load(filesystem::path(filePath).wstring());
    }
    catch (const exception& e) {
        throw runtime_error("无法加载物料尺寸文件: " + string(e.what()));
    }

    auto ws = wb.sheet_by_index(0);
    auto rows = ws.rows();

    if (rows.begin() == rows.end())
        throw runtime_error("物料尺寸文件为空");

    // 读取表头
    map<string, int> colMap;
    auto header = *rows.begin();
    for (int i = 0; i < header.length(); ++i)
    {
        string name = header[i].to_string();
        name.erase(0, name.find_first_not_of(" \t\n\r"));
        name.erase(name.find_last_not_of(" \t\n\r") + 1);
        colMap[name] = i;
    }

    // 检查必要列
    vector<string> required = { "物料编号", "物料名称", "宽(0.1mm)", "高(0.1mm)" };
    for (const auto& col : required)
    {
        if (colMap.find(col) == colMap.end())
            throw runtime_error("物料尺寸文件缺少列: " + col);
    }

    // 读取数据
    int rowNum = 2;
    for (auto it = next(rows.begin()); it != rows.end(); ++it, ++rowNum)
    {
        auto row = *it;
        if (row.empty() || row[0].to_string().empty()) continue;

        try {
            cigarette item;
            item.orderId = row[colMap["物料编号"]].to_string();
            item.name = row[colMap["物料名称"]].to_string();
            // 转换为mm（0.1mm -> mm）
            item.width = static_cast<int>(row[colMap["宽(0.1mm)"]].value<double>() / 10.0 + 0.5);
            item.height = static_cast<int>(row[colMap["高(0.1mm)"]].value<double>() / 10.0 + 0.5);
            result.push_back(item);
        }
        catch (const exception& e) {
            cerr << "警告：第" << rowNum << "行读取失败: " << e.what() << "，已跳过" << endl;
        }
    }

    return result;
}

vector<cigaretteInNum> readIncomingData(const string& filePath, const vector<cigarette>& baseData)
{
    vector<cigaretteInNum> result;
    xlnt::workbook wb;

    try {
        wb.load(filesystem::path(filePath).wstring());
    }
    catch (const exception& e) {
        throw runtime_error("无法加载来料数据文件: " + string(e.what()));
    }

    auto ws = wb.sheet_by_index(0);
    auto rows = ws.rows();

    if (rows.begin() == rows.end())
        throw runtime_error("来料数据文件为空");

    // 读取表头
    map<string, int> colMap;
    auto header = *rows.begin();
    for (int i = 0; i < header.length(); ++i)
    {
        string name = header[i].to_string();
        name.erase(0, name.find_first_not_of(" \t\n\r"));
        name.erase(name.find_last_not_of(" \t\n\r") + 1);
        colMap[name] = i;
    }

    // 检查必要列
    vector<string> required = { "订单顺序号", "来料顺序号", "物料编号", "来料数量" };
    for (const auto& col : required)
    {
        if (colMap.find(col) == colMap.end())
            throw runtime_error("来料数据文件缺少列: " + col);
    }

    // 建立物料编号到信息的映射
    unordered_map<string, cigarette> cigMap;
    for (const auto& cig : baseData)
        cigMap[cig.orderId] = cig;

    // 读取数据
    int rowNum = 2;
    for (auto it = next(rows.begin()); it != rows.end(); ++it, ++rowNum)
    {
        auto row = *it;
        if (row.empty() || row[0].to_string().empty()) continue;

        try {
            cigaretteInNum item;
            item.orderSeq = static_cast<int>(row[colMap["订单顺序号"]].value<double>());
            item.itemSeq = static_cast<int>(row[colMap["来料顺序号"]].value<double>());
            item.itemNum = static_cast<int>(row[colMap["来料数量"]].value<double>());
            item.subItemSeq = 1; // 批次内序号，展开时会更新

            string matId = row[colMap["物料编号"]].to_string();
            if (cigMap.find(matId) == cigMap.end())
                throw runtime_error("物料编号 " + matId + " 不存在于基础数据中");

            item.cigarInfo = cigMap[matId];
            result.push_back(item);
        }
        catch (const exception& e) {
            cerr << "警告：第" << rowNum << "行读取失败: " << e.what() << "，已跳过" << endl;
        }
    }

    // 按订单顺序号和来料顺序号排序
    sort(result.begin(), result.end(), [](const cigaretteInNum& a, const cigaretteInNum& b) {
        if (a.orderSeq != b.orderSeq) return a.orderSeq < b.orderSeq;
        return a.itemSeq < b.itemSeq;
        });

    return result;
}

// 展开来料批次为单条烟（严格保持顺序）
vector<cigaretteInNum> expandIncomingItems(const vector<cigaretteInNum>& original)
{
    vector<cigaretteInNum> expanded;
    for (const auto& batch : original)
    {
        for (int i = 0; i < batch.itemNum; ++i)
        {
            cigaretteInNum item = batch;
            item.subItemSeq = i + 1;
            expanded.push_back(item);
        }
    }
    return expanded;
}

// 根据烟名生成唯一颜色
COLORREF GetColorFromName(const string& name)
{
    unsigned long hash = 0;
    for (char c : name)
        hash = hash * 131 + c;

    double H = (hash % 360) / 360.0;
    double S = 0.75; // 降低饱和度，避免颜色过艳
    double V = 0.92;

    int hi = static_cast<int>(H * 6) % 6;
    double f = H * 6 - hi;
    double p = V * (1 - S);
    double q = V * (1 - f * S);
    double t = V * (1 - (1 - f) * S);

    double r, g, b;
    switch (hi) {
    case 0: r = V; g = t; b = p; break;
    case 1: r = q; g = V; b = p; break;
    case 2: r = p; g = V; b = t; break;
    case 3: r = p; g = q; b = V; break;
    case 4: r = t; g = p; b = V; break;
    default: r = V; g = p; b = q; break;
    }
    return RGB(static_cast<int>(r * 255), static_cast<int>(g * 255), static_cast<int>(b * 255));
}

// 在矩形内居中绘制文本
void DrawCenteredText(int x, int y, int w, int h, const string& text, int fontSize = 12)
{
    int len = MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, NULL, 0);
    wstring wstr(len, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.c_str(), -1, &wstr[0], len);

    settextstyle(fontSize, 0, _T("宋体"));
    setbkmode(TRANSPARENT);

    int textW = textwidth(wstr.c_str());
    int textH = textheight(wstr.c_str());

    if (textW > w - 6) {
        int maxChars = static_cast<int>((w - 12) / (fontSize / 2.0));
        if (maxChars < 2) maxChars = 2;
        wstring truncated = wstr.substr(0, maxChars) + L"..";
        textW = textwidth(truncated.c_str());
        outtextxy(x + (w - textW) / 2, y + (h - textH) / 2, truncated.c_str());
    }
    else {
        outtextxy(x + (w - textW) / 2, y + (h - textH) / 2, wstr.c_str());
    }
}

// 绘制单个码垛的垛型图
void drawPackage(const package& pkg, int packageId)
{
    initgraph(640, 520);
    setbkcolor(WHITE);
    cleardevice();

    const int offsetX = 100; // 码垛空间左上角X坐标
    const int offsetY = 450; // 码垛空间底部Y坐标（EasyX坐标系Y向下）

    // 绘制码垛空间外框
    setlinecolor(BLACK);
    setlinestyle(PS_SOLID, 2);
    rectangle(offsetX, offsetY - PALLET_HEIGHT, offsetX + PALLET_WIDTH, offsetY);
    setlinestyle(PS_SOLID, 1);

    // 绘制标题
    settextcolor(BLACK);
    settextstyle(18, 0, _T("宋体"));
    TCHAR title[120];
    _stprintf_s(title, _T("码垛号 %d | 订单 %d | %d条烟 | %d次抓取"),
        packageId, pkg.getFirstOrderSeq(), pkg.getItemCount(), pkg.getCatchCount());
    outtextxy(offsetX + 20, offsetY - PALLET_HEIGHT - 30, title);

    // 绘制坐标轴标注
    settextstyle(12, 0, _T("宋体"));
    outtextxy(offsetX - 30, offsetY - 5, _T("0"));
    outtextxy(offsetX + PALLET_WIDTH - 20, offsetY - 5, _T("440"));
    outtextxy(offsetX - 40, offsetY - PALLET_HEIGHT, _T("140"));

    // 绘制条烟
    for (const auto& r : pkg.getRects())
    {
        int left = offsetX + r.leftdownX;
        int bottom = offsetY - r.leftdownY;
        int top = bottom - r.item.totalheight;

        if (r.item.oneCatchNum == 1) {
            // 单条烟
            COLORREF color = GetColorFromName(r.item.item1.cigarInfo.name);
            setfillcolor(color);
            fillrectangle(left, top, left + r.item.totalwidth, bottom);
            rectangle(left, top, left + r.item.totalwidth, bottom);

            DrawCenteredText(left, top, r.item.totalwidth, r.item.totalheight,
                r.item.item1.cigarInfo.name, 11);

            // 绘制抓取序号（红色，左上角）
            settextcolor(RED);
            settextstyle(14, 0, _T("宋体"));
            TCHAR seq[20];
            _stprintf_s(seq, _T("%d"), r.item.catchSeq);
            outtextxy(left + 3, top + 2, seq);
        }
        else {
            // 双抓取两条烟
            int w1 = r.item.item1.cigarInfo.width;
            int w2 = r.item.item2.cigarInfo.width;

            // 左侧烟
            COLORREF color1 = GetColorFromName(r.item.item1.cigarInfo.name);
            setfillcolor(color1);
            fillrectangle(left, top, left + w1, bottom);
            rectangle(left, top, left + w1, bottom);
            DrawCenteredText(left, top, w1, r.item.totalheight,
                r.item.item1.cigarInfo.name, 11);

            // 右侧烟
            COLORREF color2 = GetColorFromName(r.item.item2.cigarInfo.name);
            setfillcolor(color2);
            fillrectangle(left + w1, top, left + w1 + w2, bottom);
            rectangle(left + w1, top, left + w1 + w2, bottom);
            DrawCenteredText(left + w1, top, w2, r.item.totalheight,
                r.item.item2.cigarInfo.name, 11);

            // 绘制抓取序号（红色，整体左上角）
            settextcolor(RED);
            settextstyle(14, 0, _T("宋体"));
            TCHAR seq[20];
            _stprintf_s(seq, _T("%d"), r.item.catchSeq);
            outtextxy(left + 3, top + 2, seq);
        }
    }

    outtextxy(offsetX + 150, offsetY + 20, _T("按任意键关闭窗口"));
    _getch();
    closegraph();
}

int main()
{
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);

    // 请根据实际文件路径修改
    const string materialPath = "D:/Auto/firstd/c++/learning/data1.xlsx";
    const string incomingPath = "D:/Auto/firstd/c++/learning/data2.xlsx";

    auto startTime = chrono::high_resolution_clock::now();

    // 1. 读取物料尺寸数据
    vector<cigarette> baseCigs;
    try {
        baseCigs = readMaterialData(materialPath);
        cout << "✅ 成功读取 " << baseCigs.size() << " 种物料尺寸数据" << endl;
    }
    catch (const exception& e) {
        cerr << "❌ 错误：" << e.what() << endl;
        return 1;
    }

    // 2. 读取来料数据并展开为单条烟
    vector<cigaretteInNum> incoming;
    try {
        incoming = readIncomingData(incomingPath, baseCigs);
        cout << "✅ 成功读取 " << incoming.size() << " 个来料批次" << endl;

        incoming = expandIncomingItems(incoming);
        cout << "✅ 展开后共 " << incoming.size() << " 条烟需要码垛" << endl;
    }
    catch (const exception& e) {
        cerr << "❌ 错误：" << e.what() << endl;
        return 1;
    }

    if (incoming.empty()) {
        cout << "ℹ️ 没有有效的来料数据，程序结束" << endl;
        return 0;
    }

    // 3. 执行码垛算法
    vector<package> packages;
    size_t idx = 0;
    int totalCatchCount = 0;
    package currentPkg;
    int currentOrder = -1;

    cout << "\n========== 开始码垛 ==========" << endl;

    while (idx < incoming.size())
    {
        const auto& item = incoming[idx];

        // 订单切换处理
        if (currentOrder != item.orderSeq) {
            if (!currentPkg.empty()) {
                packages.push_back(currentPkg);
                cout << "📦 订单 " << currentOrder << " 完成，包装 " << packages.size()
                    << "：" << currentPkg.getItemCount() << "条烟，"
                    << currentPkg.getCatchCount() << "次抓取" << endl;
                currentPkg.clear();
            }
            currentOrder = item.orderSeq;
            cout << "\n📋 开始处理订单 " << currentOrder << endl;
        }

        bool placed = false;

        // 优先尝试双抓取
        if (idx + 1 < incoming.size() &&
            incoming[idx + 1].orderSeq == item.orderSeq &&
            abs(item.cigarInfo.height - incoming[idx + 1].cigarInfo.height) <= MAX_HEIGHT_DIFF)
        {
            if (currentPkg.addDouble(item, incoming[idx + 1])) {
                placed = true;
                totalCatchCount++;
                idx += 2;
            }
        }

        // 双抓取失败则尝试单抓取
        if (!placed) {
            if (currentPkg.addSingle(item)) {
                placed = true;
                totalCatchCount++;
                idx++;
            }
        }

        // 都失败则当前包装已满，封存后新建包装重试
        if (!placed) {
            if (!currentPkg.empty()) {
                packages.push_back(currentPkg);
                cout << "📦 包装已满，封存包装 " << packages.size()
                    << "：" << currentPkg.getItemCount() << "条烟，"
                    << currentPkg.getCatchCount() << "次抓取" << endl;
                currentPkg.clear();
            }
            else {
                // 空包装都放不下，说明物料尺寸超限
                cerr << "⚠️ 警告：物料 " << item.cigarInfo.name
                    << " (宽" << item.cigarInfo.width << "mm，高" << item.cigarInfo.height
                    << "mm) 无法放入包装，已跳过" << endl;
                idx++;
            }
        }
    }

    // 加入最后一个包装
    if (!currentPkg.empty()) {
        packages.push_back(currentPkg);
        cout << "📦 订单 " << currentOrder << " 完成，包装 " << packages.size()
            << "：" << currentPkg.getItemCount() << "条烟，"
            << currentPkg.getCatchCount() << "次抓取" << endl;
    }

    // 计算运行时间
    auto endTime = chrono::high_resolution_clock::now();
    double elapsed = chrono::duration<double>(endTime - startTime).count();

    // 计算总统计数据
    int totalItems = 0;
    int maxItemsPerPackage = 0;
    int minItemsPerPackage = INT_MAX;
    for (const auto& pkg : packages) {
        int cnt = pkg.getItemCount();
        totalItems += cnt;
        maxItemsPerPackage = max(maxItemsPerPackage, cnt);
        minItemsPerPackage = min(minItemsPerPackage, cnt);
    }

    // 输出最终统计结果
    cout << "\n========== 最终码垛统计结果 ==========" << endl;
    cout << "⏱️  程序运行时间: " << fixed << setprecision(4) << elapsed << " 秒" << endl;
    cout << "📦 总包装数量: " << packages.size() << endl;
    cout << "🚬 总条烟数量: " << totalItems << endl;
    cout << "🤖 机械手总抓取次数: " << totalCatchCount << endl;
    cout << "📊 平均每包装条数: " << fixed << setprecision(2)
        << (double)totalItems / packages.size() << endl;
    cout << "📈 单包装最大条数: " << maxItemsPerPackage << endl;
    cout << "📉 单包装最小条数: " << minItemsPerPackage << endl;
    cout << "⚡ 双抓取利用率: " << fixed << setprecision(2)
        << (double)(totalItems - totalCatchCount) / totalItems * 100 << "%" << endl;

    // 4. 输出码垛数据到CSV文件
    ofstream outFile("palletizing_result.csv");
    if (!outFile) {
        cerr << "❌ 错误：无法创建结果文件 palletizing_result.csv" << endl;
        return 1;
    }

    outFile << "码垛号,抓取顺序号,订单顺序号,来料顺序号,批次内序号,卷烟名称,抓取数量\n";
    for (size_t pIdx = 0; pIdx < packages.size(); ++pIdx)
    {
        const auto& pkg = packages[pIdx];
        for (const auto& rect : pkg.getRects())
        {
            const auto& catchItem = rect.item;
            // 输出第一条烟
            outFile << pIdx + 1 << "," << catchItem.catchSeq << ","
                << catchItem.item1.orderSeq << "," << catchItem.item1.itemSeq << ","
                << catchItem.item1.subItemSeq << "," << catchItem.item1.cigarInfo.name << ","
                << catchItem.oneCatchNum << "\n";
            // 双抓取输出第二条烟
            if (catchItem.oneCatchNum == 2) {
                outFile << pIdx + 1 << "," << catchItem.catchSeq << ","
                    << catchItem.item2.orderSeq << "," << catchItem.item2.itemSeq << ","
                    << catchItem.item2.subItemSeq << "," << catchItem.item2.cigarInfo.name << ","
                    << catchItem.oneCatchNum << "\n";
            }
        }
    }
    outFile.close();
    cout << "\n✅ 码垛详细数据已保存至 palletizing_result.csv" << endl;

    // 5. 交互显示垛型图形
    cout << "\n请输入要查看的码垛号 (1-" << packages.size() << ")，输入0退出: ";
    int pkgId;
    while (cin >> pkgId && pkgId != 0)
    {
        if (pkgId >= 1 && pkgId <= (int)packages.size()) {
            drawPackage(packages[pkgId - 1], pkgId);
        }
        else {
            cout << "❌ 无效码垛号，请重新输入: ";
        }
        cout << "\n请输入要查看的码垛号 (1-" << packages.size() << ")，输入0退出: ";
    }

    cout << "\n👋 程序结束" << endl;
    return 0;
}