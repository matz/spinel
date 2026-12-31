# A subclass that stores JSON in place of Marshal, by its own dump and load.
require "pstore"
require "json"
require "tmpdir"
class JSONStore < PStore
  def dump(table) = JSON.generate(table)
  def load(content)
    content = content.read if content.respond_to?(:read)
    JSON.parse(content)
  end
  def empty_marshal_data = "{}"
  def empty_marshal_checksum = Digest::SHA512.digest("{}")
end
path = File.join(Dir.tmpdir, "sp_pstore_json_#{Process.pid}.json")
File.delete(path) if File.exist?(path)
s = JSONStore.new(path)
s.transaction { s["a"] = [1, 2]; s["b"] = {"c" => "d"} }
s.transaction(true) { p s["a"], s["b"], s.roots }
puts File.read(path)
File.delete(path)
