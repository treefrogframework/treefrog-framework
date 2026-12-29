#pragma once
#include <QByteArray>
#include <QStringList>
#include <TGlobal>
#include <TKvsDatabase>
#include <TfNamespace>

struct hash_header_t;
class TSharedMemoryKvsDriver;


class T_CORE_EXPORT TSharedMemoryKvs {
public:
    class Bucket {
    public:
        QByteArray key;
        qint64 expires {0};  // msecs since epoch
        QByteArray value;

        bool isExpired() const
        {
            return expires <= Tf::getMSecsSinceEpoch();
        }

        void clear()
        {
            key.resize(0);
            value.resize(0);
            expires = 0;
        }

        friend QDataStream &operator<<(QDataStream &ds, const Bucket &bucket)
        {
            ds << bucket.key << bucket.expires << bucket.value;
            return ds;
        }

        friend QDataStream &operator>>(QDataStream &ds, Bucket &bucket)
        {
            ds >> bucket.key >> bucket.expires >> bucket.value;
            return ds;
        }
    };

    class T_CORE_EXPORT WriteLockingIterator {
    public:
        ~WriteLockingIterator();
        const QByteArray &key() const;
        const QByteArray &value() const;
        bool isExpired() const;
        const QByteArray &operator*() const;
        WriteLockingIterator &operator++();
        bool operator==(const WriteLockingIterator &other) const { return _hash == other._hash && _it == other._it && _item == other._item; }
        bool operator!=(const WriteLockingIterator &other) const { return !(*this == other); }
        void remove();
    private:
        WriteLockingIterator(TSharedMemoryKvs *hash, uint it);
        void search();

        TSharedMemoryKvs *_hash {nullptr};
        uint _it {0};  // index of the slot
        uint64_t _item {0};  // offset of the current item
        uint64_t _next {0};  // offset of the next item in the slot
        bool _locked {false};
        Bucket _tmpbk;
        friend class TSharedMemoryKvs;
    };

    TSharedMemoryKvs();
    ~TSharedMemoryKvs();

    QByteArray get(const QByteArray &key);
    bool set(const QByteArray &key, const QByteArray &value, int seconds);
    bool remove(const QByteArray &key);
    uint count() const;
    uint tableSize() const;
    void clear();
    void gc();
    float loadFactor() const;
    bool lock();
    bool unlock();

    WriteLockingIterator begin();
    WriteLockingIterator end();

    static bool initialize(const QString &name, const QString &options);  // only first time in system
    void cleanup();

protected:
    bool read(const QByteArray &key, int64_t now, uint64_t seq, QByteArray &value) const;
    uint64_t readSeq() const;
    bool verifySeq(uint64_t seq) const;
    uint64_t *findLink(uint64_t *slot, uint64_t hash, const QByteArray &key) const;
    void removeItem(uint64_t *link);
    void updateFilter(uint64_t *slot);
    uint removeExpired(uint first, uint last, uint64_t skip = 0, uint *checked = nullptr);
    bool grow();

private:
    TSharedMemoryKvs(Tf::KvsEngine engine);
    TSharedMemoryKvsDriver *driver();
    const TSharedMemoryKvsDriver *driver() const;
    static hash_header_t *createHeader(TSharedMemoryKvsDriver *driver);
    static hash_header_t *findHeader(TSharedMemoryKvsDriver *driver);

    TKvsDatabase::Handle &_database;
    hash_header_t *_h {nullptr};

    friend class TCacheSharedMemoryStore;
    T_DISABLE_COPY(TSharedMemoryKvs)
    T_DISABLE_MOVE(TSharedMemoryKvs)
};
