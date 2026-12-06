# File.open with a block closes the file when the block raises, breaks, nexts, returns or throws.
require "tmpdir"

TMP_PATH = File.join(Dir.tmpdir, "file_open_block_closes_on_every_exit.#{Process.pid}.tmp")
$f = nil

# a method named open in an unrelated class is not File.open
class Valve
  def open = :valve
end
p Valve.new.open

# a top-level open is Object#open, which File.open does not reach: IO's singleton open is found first
def open(*) = :kernel_open
p open

def by_raise
  File.open("/etc/hosts") { |f| $f = f; raise "x" }
rescue
  :raised
end
def by_read_error
  File.open(Dir.tmpdir, "rb") { |f| $f = f; f.read(10) }
rescue SystemCallError
  :eisdir
end
def by_break = File.open("/etc/hosts") { |f| $f = f; break :broke }
def by_return
  File.open("/etc/hosts") { |f| $f = f; return :returned }
  :not_reached
end
def by_next = [1, 2].map { |i| File.open("/etc/hosts") { |f| $f = f; next i * 10 } }
def by_throw = catch(:out) { File.open("/etc/hosts") { |f| $f = f; throw :out, :thrown } }
def by_write_raise
  File.open(TMP_PATH, "w") { |f| $f = f; f.write("a"); raise "x" }
rescue
  :write_raised
end
def by_normal = File.open("/etc/hosts") { |f| $f = f; f.closed? ? :closed : :open }
def by_inner_close = File.open("/etc/hosts") { |f| $f = f; f.close; 7 }
def by_reassign
  File.open("/etc/hosts") { |f| $f = f; f = nil; raise "x" }
rescue
  :reassigned
end
def by_two_params
  File.open("/etc/hosts") { |f, _| $f = f; f = 1; return :two_params }
end

%i[by_raise by_read_error by_break by_return by_next by_throw by_write_raise by_normal by_inner_close by_reassign by_two_params].each do |m|
  $f = nil
  r = send(m)
  puts "#{m}: #{r.inspect} closed=#{$f.closed?}"
end
File.delete(TMP_PATH)

# a block that cannot hand out its file: the descriptor it held is free again after the block
def by_no_param
  File.open("/etc/hosts") { raise "x" }
rescue
  :no_param
end
def by_value = File.open("/etc/hosts") { :value }
def by_default_write = File.open("/etc/hosts") { |f, extra = (f = nil)| 7 }

def fd_freed(m)
  a = File.open("/etc/hosts")
  n = a.fileno
  a.close
  r = send(m)
  b = File.open("/etc/hosts")
  freed = b.fileno == n
  b.close
  "#{r.inspect} freed=#{freed}"
end

%i[by_no_param by_value by_default_write].each { |m| puts "#{m}: #{fd_freed(m)}" }
