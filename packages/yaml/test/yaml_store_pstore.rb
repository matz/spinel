# YAML::Store: a PStore that keeps its table as YAML. A transaction writes
# the file CRuby writes, and a read-only one reads it back.
require "yaml/store"
require "tmpdir"
path = File.join(Dir.tmpdir, "sp_yaml_pstore_#{Process.pid}.yml")
begin
  s = YAML::Store.new(path)
  s.transaction { s["names"] = ["a", "b"]; s["n"] = 3; s["h"] = {"x" => 1.5, "y" => nil} }
  s.transaction(true) { p s["names"], s["n"], s["h"], s.roots }
  s.transaction { s["n"] += 1; s.delete("names") }
  puts File.read(path)
  p YAML::Store.new(path).transaction(true) { |t| t["n"] }
ensure
  File.delete(path) if File.exist?(path)
end
