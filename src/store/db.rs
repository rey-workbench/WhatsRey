use std::fs;
use std::os::unix::fs::DirBuilderExt;
use std::path::PathBuf;
use std::sync::Mutex;
use redb::{Database, TableDefinition};
use crate::config::{APP_DATA_SUBDIR, WA_DB_FILE};

const KV: TableDefinition<&str, &[u8]> = TableDefinition::new("kv");

struct DbState { path: PathBuf, db: Option<Database> }
static DB_MU: Mutex<DbState> = Mutex::new(DbState { path: PathBuf::new(), db: None });

pub fn data_dir() -> PathBuf {
    let base = std::env::var("XDG_DATA_HOME").ok().filter(|s| !s.is_empty()).map(PathBuf::from)
        .unwrap_or_else(|| std::env::var("HOME").ok().map(|h| PathBuf::from(h).join(".local/share")).unwrap_or_else(|| PathBuf::from(".")));
    let dir = base.join(APP_DATA_SUBDIR);
    let _ = fs::DirBuilder::new().recursive(true).mode(0o700).create(&dir);
    dir
}

pub fn store_path(name: &str) -> PathBuf { data_dir().join(name) }

fn with_db<T, F: FnOnce(&Database) -> Option<T>>(f: F) -> Option<T> {
    let p = store_path(WA_DB_FILE);
    let mut st = DB_MU.lock().unwrap();
    if st.db.is_none() || st.path != p {
        st.db = Database::create(&p).ok();
        st.path = p;
    }
    f(st.db.as_ref()?)
}

pub fn kv_get(key: &str) -> Option<Vec<u8>> {
    with_db(|db| {
        let tx = db.begin_read().ok()?;
        let t = tx.open_table(KV).ok()?;
        Some(t.get(key).ok()??.value().to_vec())
    })
}

pub fn kv_put(key: &str, val: &[u8]) -> bool {
    with_db(|db| {
        let tx = db.begin_write().ok()?;
        { let mut t = tx.open_table(KV).ok()?; t.insert(key, val).ok()?; }
        tx.commit().ok()?;
        Some(())
    }).is_some()
}

pub fn kv_del(key: &str) {
    let _ = with_db(|db| {
        let tx = db.begin_write().ok()?;
        { let mut t = tx.open_table(KV).ok()?; let _ = t.remove(key); }
        tx.commit().ok()?;
        Some(())
    });
}

pub fn kv_del_prefix(prefix: &str) {
    for (k, _) in kv_scan_prefix(prefix) { kv_del(&k); }
}

pub fn kv_scan_prefix(prefix: &str) -> Vec<(String, Vec<u8>)> {
    with_db(|db| {
        let tx = db.begin_read().ok()?;
        let t = tx.open_table(KV).ok()?;
        let mut out = Vec::new();
        for item in t.range(prefix..).ok()? {
            let (k, v) = item.ok()?;
            if !k.value().starts_with(prefix) { break; }
            out.push((k.value().to_string(), v.value().to_vec()));
        }
        Some(out)
    }).unwrap_or_default()
}
