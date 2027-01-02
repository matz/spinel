# An unknown option of spawn raises in a program whose own classes, or Set, define each, [] and delete
require "set"
class Items
  include Enumerable
  def initialize(*a) = @a = a
  def each(&b) = @a.each(&b)
  def [](i) = @a[i]
  def delete(x) = @a.delete(x)
  def self.update(*) = :updated
end
def try
  p yield
rescue ArgumentError => e
  puts e.message
end
i = Items.new(1, 2)
p i.to_a, i[1], i.delete(1), Items.update, Set[1, 1]
try { spawn("sh", "-c", "echo ran", bogus: 1) }
try { spawn("sh", "-c", "echo ran", exception: true) }
try { system("echo ran", bogus: 1) }
try { IO.popen("echo ran", bogus: 1, &:read) }
pid = spawn("sh", "-c", "exit 3", chdir: "/")
Process.wait(pid)
p $?.exitstatus
