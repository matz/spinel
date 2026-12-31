# A Struct, an object of the program's own and nested literals survive the
# round trip through Marshal; ultra_safe writes through a renamed temp file
# and leaves none behind; a read-only transaction of a missing file is empty
# and makes no file.
require "pstore"
require "tmpdir"
Point = Struct.new(:x, :y)
class Account
  attr_reader :name, :balance
  def initialize(name, balance) = (@name, @balance = name, balance)
  def deposit(n) = @balance += n
end
dir = File.join(Dir.tmpdir, "sp_pstore_objects_#{Process.pid}")
Dir.mkdir(dir)
path = File.join(dir, "a.store")
begin
  missing = PStore.new(path)
  p missing.transaction(true) { missing.roots }
  p File.exist?(path)
  s = PStore.new(path, true)
  s.ultra_safe = true
  s.transaction do
    s[:origin] = Point.new(1, 2)
    s[:acct] = Account.new("ann", 10)
    s[:list] = [1, 2.5, nil, "x", :y, {k: [true]}]
  end
  s.transaction { s[:acct].deposit(5) }
  r = PStore.new(path)
  r.transaction(true) do
    p r[:origin], r[:origin].x
    a = r[:acct]
    p a.class, a.name, a.balance
    p r[:list]
    p r.roots.sort
  end
  p Dir.children(dir)
ensure
  Dir.children(dir).each { |f| File.delete(File.join(dir, f)) }
  Dir.rmdir(dir)
end
