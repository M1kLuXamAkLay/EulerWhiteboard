#pragma once

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

#include "ink/document.h"

namespace euler {

// Единственный объект, видимый из JS как `euler`. Все вызовы — на GUI-потоке.
//
// Контракт с JS:
//   * свойства (Q_PROPERTY) читаются синхронно и всегда актуальны через NOTIFY;
//   * действия — Q_INVOKABLE void, каждое первым аргументом принимает token и
//     отвечает сигналом actionFinished(token, result). Один путь на все операции
//     снимает неоднозначность «синхронный возврат vs. колбэк» у non-void методов
//     QWebChannel и позволяет нескольким вызовам лететь одновременно;
//   * чтение штрихов идёт тем же путём (requestStrokes → actionFinished).
//
// Через мост проходит одно событие на штрих (commitStroke), а не каждая точка
// пера: мокрые чернила рисует JS, C++ получает готовый штрих на pointerup.
class DocumentBridge final : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(int pageCount READ pageCount NOTIFY pageCountChanged)
    Q_PROPERTY(bool dirty READ isDirty NOTIFY dirtyChanged)
    Q_PROPERTY(QString documentPath READ documentPath NOTIFY documentPathChanged)
    Q_PROPERTY(QString displayName READ displayName NOTIFY documentPathChanged)

public:
    explicit DocumentBridge(QObject* parent = nullptr);

    QString version() const;
    int pageCount() const;
    bool isDirty() const { return m_dirty; }
    QString documentPath() const { return m_path; }
    QString displayName() const;

    Q_INVOKABLE void requestStrokes(int token, int pageIndex);

    Q_INVOKABLE void commitStroke(int token, int pageIndex, const QString& pointsBase64,
                                  const QString& colorHex, double widthMm, int toolId);
    Q_INVOKABLE void eraseStrokes(int token, int pageIndex, const QString& pointsBase64,
                                  double radiusMm);

    Q_INVOKABLE void undo(int token, int pageIndex);
    Q_INVOKABLE void redo(int token, int pageIndex);
    Q_INVOKABLE void addPage(int token);
    Q_INVOKABLE void removePage(int token, int pageIndex);

    Q_INVOKABLE void save(int token);
    Q_INVOKABLE void saveAs(int token);
    Q_INVOKABLE void openDocument(int token);

    // --- новые возможности: выделение, слои, экспорт ---
    Q_INVOKABLE void selectByRect(int token, int pageIndex, int minX, int minY, int maxX, int maxY);
    Q_INVOKABLE void moveSelection(int token, int pageIndex, int dx, int dy);
    Q_INVOKABLE void deleteSelection(int token, int pageIndex);
    Q_INVOKABLE void clearSelection(int token, int pageIndex);

    Q_INVOKABLE void requestLayers(int token, int pageIndex);
    Q_INVOKABLE void addLayer(int token, int pageIndex, const QString& name);
    Q_INVOKABLE void removeLayer(int token, int pageIndex, int layerIndex);
    Q_INVOKABLE void renameLayer(int token, int pageIndex, int layerIndex, const QString& name);
    Q_INVOKABLE void setLayerVisible(int token, int pageIndex, int layerIndex, bool visible);
    Q_INVOKABLE void setLayerLocked(int token, int pageIndex, int layerIndex, bool locked);
    Q_INVOKABLE void setActiveLayer(int token, int pageIndex, int layerIndex);

    Q_INVOKABLE void exportSvg(int token, int pageIndex);

signals:
    void pageCountChanged();
    void dirtyChanged();
    void documentPathChanged();

    // Документ целиком заменён (открытие файла, добавление/удаление страницы):
    // JS перестраивает карусель и перечитывает штрихи.
    void documentReplaced();
    // Изменилась конкретная страница. JS игнорирует её для страницы, которая
    // только что зафиксировала штрих сама, — чтобы не перечитывать дважды.
    void documentChanged(int pageIndex);

    void actionFinished(int token, const QVariantMap& result);

    void statusChanged(const QString& message);
    void errorRaised(const QString& code, const QString& message);

private:
    ink::Page* pageAt(int pageIndex);
    const ink::Page* pageAt(int pageIndex) const;

    void markChanged(int pageIndex);
    void setPath(const QString& path);
    void fail(const QString& code, const QString& message);
    static QVariantMap encodeStroke(const ink::Stroke& stroke);
    static QVariantMap ok();

    ink::Document m_document;
    QString m_path;
    bool m_dirty = false;
};

} // namespace euler
