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
        bool operator==(const WriteLockingIterator &other) const { return _hash == other._hash && _it == other._it; }
        bool operator!=(const WriteLockingIterator &other) const { return _hash != other._hash || _it != other._it; }
        void remove();
    private:
        WriteLockingIterator(TSharedMemoryKvs *hash, uint it);
        void search();

        TSharedMemoryKvs *_hash {nullptr};
        uint _it {0};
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
    void rehash();
    bool lock();
    bool unlock();

    WriteLockingIterator begin();
    WriteLockingIterator end();

    static bool initialize(const QString &name, const QString &options);  // only first time in system
    void cleanup();

protected:
    uint find(const QByteArray &key) const;
    bool read(const QByteArray &key, int64_t now, QByteArray &value) const;
    uint64_t readSeq() const;
    bool verifySeq(uint64_t seq) const;
    bool find(uint index, Bucket &bucket) const;
    int searchIndex(int first);
    uint index(const QByteArray &key) const;
    uint next(uint index) const;
    void remove(uint index);
    uint removeExpired(uint skip);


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
