/*
 * Copyright (C) 2020 ~ 2022 LiuMingHang.
 * SPDX-License-Identifier: GPL-3.0-or-later
 */
#include "core/aimodels.h"
#include "core/docaligner.h"
#include "ui/localdialogs.h"
#include "ui/localviews.h"

#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QtMath>
#include <QtTest/QtTest>

#include <cmath>
#include <vector>

namespace {

// 生成带透视纸张的“桌面拍照文档”合成图，纸张四角与期望归一化坐标一致
QImage makeDocumentPhoto(int w, int h, QPolygonF *expectedQuad = nullptr)
{
    QImage img(w, h, QImage::Format_ARGB32);
    quint32 seed = 20261231u;
    auto rnd = [&seed]() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<float>((seed >> 8) & 0xFFFF) / 65535.f;
    };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const float n = (rnd() - 0.5f) * 16.f;
            const int r = qBound(0, qRound(72 + 28.f * x / w + n), 255);
            const int g = qBound(0, qRound(50 + 20.f * y / h + n), 255);
            const int b = qBound(0, qRound(36 + 14.f * x / w + n), 255);
            img.setPixelColor(x, y, QColor(r, g, b));
        }
    }

    QPolygonF quad;
    quad << QPointF(w * 0.25, h * 0.11) << QPointF(w * 0.73, h * 0.15)
         << QPointF(w * 0.80, h * 0.86) << QPointF(w * 0.16, h * 0.80);
    if (expectedQuad)
        *expectedQuad = quad;

    QPainter p(&img);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(243, 243, 237));
    p.drawPolygon(quad);

    // 纸张上的文字行与一条红色印章线，帮助模型识别文档
    p.setRenderHint(QPainter::Antialiasing, false);
    p.setPen(QPen(QColor(82, 82, 88), 4));
    for (int i = 0; i < 14; ++i) {
        const double t = 0.18 + i * 0.045;
        const QPointF a(w * (0.27 + i * 0.004), h * t);
        const QPointF b(w * (0.66 + i * 0.004), h * (t - 0.012));
        p.drawLine(a, b);
    }
    p.setPen(QPen(QColor(150, 55, 52), 9));
    p.drawLine(QPointF(w * 0.30, h * 0.76), QPointF(w * 0.55, h * 0.73));
    p.end();
    return img;
}

QPolygonF normalizedQuad(const QPolygonF &pixelQuad, const QSize &size)
{
    QPolygonF q;
    for (const QPointF &pt : pixelQuad)
        q << QPointF(pt.x() / size.width(), pt.y() / size.height());
    return q;
}

double pointDistance(const QPointF &a, const QPointF &b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

} // namespace

class TestDocAligner : public QObject
{
    Q_OBJECT
private slots:
    void modelsEmbedded();
    void heatmapPostprocessOrdersCorners();
    void heatmapPostprocessRejectsMissingCorner();
    void heatmapPostprocessRejectsDegenerateQuad();
    void detectSyntheticDocument();
    void detectInvalidInput();
    void dialogAutoDetectFillsQuad();
};

void TestDocAligner::modelsEmbedded()
{
    const QStringList models = AiModels::builtinModels();
    QVERIFY(models.contains(QStringLiteral("docaligner_lcnet100.param")));
    QVERIFY(models.contains(QStringLiteral("docaligner_lcnet100.bin")));
    bool ok = false;
    QString err;
    const QByteArray param = AiModels::load(QStringLiteral("docaligner_lcnet100.param"), &ok, &err);
    QVERIFY2(ok, qPrintable(err));
    QVERIFY(param.size() > 1000);
    QCOMPARE(AiModels::sha256Hex(param).size(), 64);
    QVERIFY(AiModels::available(QStringLiteral("docaligner_lcnet100.bin")));
    QVERIFY(!AiModels::available(QStringLiteral("missing.bin")));
    bool badOk = true;
    AiModels::load(QStringLiteral("../qrc.qrc"), &badOk, nullptr);
    QVERIFY(!badOk);
}

void TestDocAligner::heatmapPostprocessOrdersCorners()
{
    const int s = 64;
    std::vector<float> ch[4];
    for (int c = 0; c < 4; ++c)
        ch[c].assign(s * s, 0.f);
    auto blob = [s](std::vector<float> &buf, double cx, double cy, double sigma, float peak) {
        for (int y = 0; y < s; ++y) {
            for (int x = 0; x < s; ++x) {
                const double d2 = (x - cx) * (x - cx) + (y - cy) * (y - cy);
                const float v = peak * static_cast<float>(std::exp(-d2 / (2.0 * sigma * sigma)));
                buf[y * s + x] = std::max(buf[y * s + x], v);
            }
        }
    };
    blob(ch[0], 12, 10, 2.4, 0.92f);
    blob(ch[1], 52, 14, 2.4, 0.88f);
    blob(ch[2], 50, 52, 2.4, 0.90f);
    blob(ch[3], 10, 50, 2.4, 0.86f);
    // 左上通道加入一个较小的杂斑，最大连通域应仍是主角点
    blob(ch[0], 42, 40, 1.2, 0.55f);

    const float *ptrs[4] = { ch[0].data(), ch[1].data(), ch[2].data(), ch[3].data() };
    const DocQuadResult res = docQuadFromHeatmaps(ptrs, s, s, QSize(800, 600), 0.3f);
    QVERIFY2(res.valid, qPrintable(res.error));
    QCOMPARE(res.quad.size(), 4);
    QVERIFY(res.confidence > 0.9f);

    const QPointF expected[4] = {
        QPointF(12.0 / s, 10.0 / s), QPointF(52.0 / s, 14.0 / s),
        QPointF(50.0 / s, 52.0 / s), QPointF(10.0 / s, 50.0 / s),
    };
    for (int i = 0; i < 4; ++i)
        QVERIFY2(pointDistance(res.quad.at(i), expected[i]) < 0.04,
                 qPrintable(QStringLiteral("corner %1: (%2,%3) vs (%4,%5)")
                                .arg(i).arg(res.quad.at(i).x()).arg(res.quad.at(i).y())
                                .arg(expected[i].x()).arg(expected[i].y())));
}

void TestDocAligner::heatmapPostprocessRejectsMissingCorner()
{
    const int s = 32;
    std::vector<float> ch[4];
    for (int c = 0; c < 4; ++c)
        ch[c].assign(s * s, 0.f);
    auto blob = [s](std::vector<float> &buf, int cx, int cy) {
        for (int y = cy - 2; y <= cy + 2; ++y)
            for (int x = cx - 2; x <= cx + 2; ++x)
                if (x >= 0 && y >= 0 && x < s && y < s)
                    buf[y * s + x] = 0.9f;
    };
    blob(ch[0], 6, 6);
    blob(ch[1], 26, 6);
    // ch[2] 缺失（右下角）
    blob(ch[3], 6, 26);
    const float *ptrs[4] = { ch[0].data(), ch[1].data(), ch[2].data(), ch[3].data() };
    const DocQuadResult res = docQuadFromHeatmaps(ptrs, s, s, QSize(400, 300), 0.3f);
    QVERIFY(!res.valid);
    QVERIFY2(res.error.contains(QStringLiteral("右下")), qPrintable(res.error));
}

void TestDocAligner::heatmapPostprocessRejectsDegenerateQuad()
{
    const int s = 32;
    std::vector<float> ch[4];
    for (int c = 0; c < 4; ++c) {
        ch[c].assign(s * s, 0.f);
        for (int y = 10; y <= 14; ++y)
            for (int x = 10; x <= 14; ++x)
                ch[c][y * s + x] = 0.8f;
    }
    const float *ptrs[4] = { ch[0].data(), ch[1].data(), ch[2].data(), ch[3].data() };
    const DocQuadResult res = docQuadFromHeatmaps(ptrs, s, s, QSize(400, 300), 0.3f);
    QVERIFY(!res.valid);
    QVERIFY2(!res.error.isEmpty(), qPrintable(res.error));
}

void TestDocAligner::detectSyntheticDocument()
{
    QVERIFY2(DocAligner::instance().isAvailable(),
             qPrintable(DocAligner::instance().lastError()));
    QPolygonF expectedPx;
    const QImage doc = makeDocumentPhoto(960, 720, &expectedPx);
    const DocQuadResult res = DocAligner::instance().detect(doc);
    QVERIFY2(res.valid, qPrintable(res.error));
    QVERIFY2(res.confidence >= 0.3f, qPrintable(QString::number(res.confidence)));

    const QPolygonF expected = normalizedQuad(expectedPx, doc.size());
    QCOMPARE(res.quad.size(), 4);
    for (int i = 0; i < 4; ++i) {
        QVERIFY2(pointDistance(res.quad.at(i), expected.at(i)) < 0.08,
                 qPrintable(QStringLiteral("corner %1: (%2,%3) vs (%4,%5)")
                                .arg(i).arg(res.quad.at(i).x()).arg(res.quad.at(i).y())
                                .arg(expected.at(i).x()).arg(expected.at(i).y())));
    }
    // 顺序：左上 → 右上 → 右下 → 左下
    QVERIFY(res.quad.at(0).x() < res.quad.at(1).x());
    QVERIFY(res.quad.at(0).y() < res.quad.at(3).y());
    QVERIFY(res.quad.at(2).y() > res.quad.at(1).y());
}

void TestDocAligner::detectInvalidInput()
{
    const DocQuadResult nullRes = DocAligner::instance().detect(QImage());
    QVERIFY(!nullRes.valid);
    QVERIFY(!nullRes.error.isEmpty());

    QImage blank(160, 120, QImage::Format_ARGB32);
    blank.fill(QColor(128, 128, 128));
    const DocQuadResult blankRes = DocAligner::instance().detect(blank);
    QVERIFY(!blankRes.valid);
    QVERIFY(!blankRes.error.isEmpty());
}

void TestDocAligner::dialogAutoDetectFillsQuad()
{
    QPolygonF expectedPx;
    const QImage doc = makeDocumentPhoto(960, 720, &expectedPx);
    PerspectiveDialog dlg(doc);
    auto *btn = dlg.findChild<QPushButton *>(QStringLiteral("perspectiveAutoDetect"));
    auto *status = dlg.findChild<QLabel *>(QStringLiteral("perspectiveDetectStatus"));
    QVERIFY(btn && status);

    PerspectiveView *view = dlg.view();
    QVERIFY(view);
    const QPolygonF before = view->quad();
    QCOMPARE(before.at(2), QPointF(1.0, 1.0));

    QSignalSpy spy(view, &PerspectiveView::quadChanged);
    btn->click();
    QVERIFY(spy.count() >= 1);
    const QPolygonF after = view->quad();
    QVERIFY(after.at(2) != QPointF(1.0, 1.0));
    QVERIFY2(status->text().contains(QStringLiteral("已自动检测")), qPrintable(status->text()));

    const QPolygonF expected = normalizedQuad(expectedPx, doc.size());
    for (int i = 0; i < 4; ++i)
        QVERIFY2(pointDistance(after.at(i), expected.at(i)) < 0.08,
                 qPrintable(QStringLiteral("corner %1: (%2,%3) vs (%4,%5)")
                                .arg(i).arg(after.at(i).x()).arg(after.at(i).y())
                                .arg(expected.at(i).x()).arg(expected.at(i).y())));

    auto *reset = dlg.findChild<QPushButton *>(QStringLiteral("perspectiveReset"));
    QVERIFY(reset);
    reset->click();
    QCOMPARE(view->quad().at(0), QPointF(0.0, 0.0));
    QCOMPARE(view->quad().at(2), QPointF(1.0, 1.0));
}

QObject *g_tDocAligner = new TestDocAligner();
#include "test_docaligner.moc"
