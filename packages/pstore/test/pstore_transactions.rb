# A transaction writes, a read-only one reads; abort, commit, fetch, delete,
# roots, and the errors PStore raises for misuse.
require "tmpdir"
require "pstore"
path = File.join(Dir.tmpdir, "sp_pstore_forms_#{Process.pid}.store")
File.delete(path) if File.exist?(path)
store = PStore.new(path)
store.transaction do
  store[:names] = ["a", "b"]
  store["count"] = 3
  store[:conf] = {debug: true, level: 2.5}
end
store.transaction(true) do
  p store.roots
  p store[:names], store["count"], store[:conf]
  p store.fetch(:missing, :dflt)
  p store.key?(:names), store.root?(:nope)
end
store.transaction do
  store["count"] += 1
  store.delete(:names)
  store.abort
end
store.transaction(true) { p store["count"], store.keys }
store.transaction { store["count"] = 10; store.commit; store["count"] = 99 }
p store.transaction(true) { store["count"] }
begin
  store.transaction(true) { store[:x] = 1 }
rescue PStore::Error => e
  p e.message
end
begin
  store.transaction { store.transaction {} }
rescue PStore::Error => e
  p e.message
end
begin
  store.transaction { store.fetch(:nope) }
rescue PStore::Error => e
  p e.message
end
p File.size(path) > 0, store.path == path
File.delete(path)
