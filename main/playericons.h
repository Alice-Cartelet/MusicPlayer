#pragma once
#include <QIcon>
#include <QPainter>
#include <QPainterPath>

namespace PlayerIcons {
enum Symbol { Sliders, Float, Picture, Code, Monitor, Spark, Layers, Lyrics,
              Search, Folder, Previous, Play, Pause, Next, Wave, Minimize, Pin, Close };

inline QIcon icon(Symbol symbol, QColor color)
{
    QPixmap art(72, 72);
    art.fill(Qt::transparent);
    QPainter p(&art);
    p.scale(3, 3);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(color, 1.8, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    auto line = [&](int x, int y, int u, int v) { p.drawLine(x,y,u,v); };
    switch (symbol) {
    case Sliders:
        line(3,7,6,7); line(11,7,21,7); p.drawEllipse(QPointF(8.5,7),2.5,2.5);
        line(3,17,13,17); line(18,17,21,17); p.drawEllipse(QPointF(15.5,17),2.5,2.5); break;
    case Float:
        p.drawRoundedRect(3,4,18,16,3,3); line(7,10,17,10); line(7,14,13,14); break;
    case Picture:
        p.drawRoundedRect(3,3,18,18,3,3); p.drawEllipse(QPoint(8,8),1,1);
        p.drawPolyline(QPolygon{{3,17},{8,13},{11,16},{17,10},{21,14}}); break;
    case Code:
        p.drawPolyline(QPolygon{{7,7},{2,12},{7,17}}); line(14,4,10,20);
        p.drawPolyline(QPolygon{{17,7},{22,12},{17,17}}); break;
    case Monitor:
        p.drawRoundedRect(2,4,20,13,2,2); line(12,17,12,21); line(8,21,16,21); break;
    case Spark:
        p.drawPolygon(QPolygon{{10,4},{12,11},{19,13},{12,15},{10,22},{8,15},{1,13},{8,11}});
        line(19,2,19,8); line(16,5,22,5); break;
    case Layers:
        p.drawPolygon(QPolygon{{2,8},{12,3},{22,8},{12,13}});
        for (int y : {12,16}) p.drawPolyline(QPolygon{{2,y},{12,y+5},{22,y}});
        break;
    case Lyrics:
        line(3,5,20,5); line(3,11,12,11); line(3,17,8,17);
        p.drawEllipse(13,16,5,4); line(18,18,18,10); line(18,10,21,11); break;
    case Search: p.drawEllipse(3,3,14,14); line(16,16,21,21); break;
    case Folder: p.drawPolygon(QPolygon{{2,5},{9,5},{12,8},{22,8},{22,19},{2,19}}); break;
    case Minimize: line(5,12,19,12); break;
    case Close: line(5,5,19,19); line(5,19,19,5); break;
    case Pin:
        p.translate(12,12);
        p.rotate(36);
        p.drawPolygon(QPolygon{{-5,-8},{5,-8},{3,-6},{3,0},{6,3},{-6,3},{-3,0},{-3,-6}});
        line(0,3,0,10); break;
    case Wave:
        for (int i=0; i<5; ++i) {
            const int h = i==2 ? 9 : i%2 ? 6 : 3;
            line(4+i*4,12-h,4+i*4,12+h);
        }
        break;
    default:
        p.setPen(Qt::NoPen);
        p.setBrush(color);
        if (symbol == Previous) { p.translate(24,0); p.scale(-1,1); }
        if (symbol == Pause) {
            for (int x : {5,14}) p.drawRoundedRect(x,4,5,16,1,1);
        } else if (symbol == Play) p.drawPolygon(QPolygon{{6,3},{21,12},{6,21}});
        else {
            p.drawPolygon(QPolygon{{4,5},{16,12},{4,19}});
            p.drawRoundedRect(17,5,3,14,1,1);
        }
    }
    p.end();
    art.setDevicePixelRatio(3);
    QIcon icon(art);
    icon.addPixmap(art, QIcon::Selected);
    return icon;
}
}
