#include "BubbleFrame.h"
#include <QPainter>
#include <QDebug>

const int WIDTH_SANJIAO  = 7;  //三角宽

BubbleFrame::BubbleFrame(ChatRole role, QWidget *parent)
    :QFrame(parent)
    ,m_role(role)
    ,m_margin(5)
{
    m_pHLayout = new QHBoxLayout();
    if(m_role == ChatRole::Self)
        m_pHLayout->setContentsMargins(m_margin, m_margin, WIDTH_SANJIAO + m_margin, m_margin);
    else
        m_pHLayout->setContentsMargins(WIDTH_SANJIAO + m_margin, m_margin, m_margin, m_margin);

    this->setLayout(m_pHLayout);
}

void BubbleFrame::setMargin(int margin)
{
    Q_UNUSED(margin);
    //m_margin = margin;
}

void BubbleFrame::setWidget(QWidget *w)
{
    if(m_pHLayout->count() > 0)
        return ;
    else{
        m_pHLayout->addWidget(w);
    }
}

void BubbleFrame::paintEvent(QPaintEvent *e)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    if(m_role == ChatRole::Other)
    {
        //画气泡
        QColor bk_color(QStringLiteral("#FFFFFF"));
        painter.setPen(QPen(QColor(QStringLiteral("#E2E9E5")), 1.0));
        painter.setBrush(QBrush(bk_color));
        QRect bk_rect = QRect(WIDTH_SANJIAO, 0, this->width()-WIDTH_SANJIAO, this->height());
        painter.drawRoundedRect(bk_rect.adjusted(0, 0, -1, -1), 10, 10);
        //画小三角
        painter.setPen(Qt::NoPen);
        QPointF points[3] = {
            QPointF(bk_rect.x()+1, 15),
            QPointF(bk_rect.x()+1, 24),
            QPointF(bk_rect.x()-WIDTH_SANJIAO+1, 19),
        };
        painter.drawPolygon(points, 3);
    }
    else
    {
        QColor bk_color(QStringLiteral("#95EC69"));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(bk_color));
        //画气泡
        QRect bk_rect = QRect(0, 0, this->width()-WIDTH_SANJIAO, this->height());
        painter.drawRoundedRect(bk_rect,10,10);
        //画三角
        QPointF points[3] = {
            QPointF(bk_rect.x()+bk_rect.width()-1, 15),
            QPointF(bk_rect.x()+bk_rect.width()-1, 24),
            QPointF(bk_rect.x()+bk_rect.width()+WIDTH_SANJIAO-1, 19),
        };
        painter.drawPolygon(points, 3);

    }

    return QFrame::paintEvent(e);
}
