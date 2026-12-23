# An overtaken class variable of each kind raises CRuby's RuntimeError
# where it is read, written or op-written, and only there: an arm that
# does not run reads nothing.
class A
  @@n = 1
  @@a = [1]
  @@f = 1.5
  @@h = { k: 1 }
end
module B
  @@n = 2
  @@a = [2]
  @@f = 2.5
  @@h = { k: 2 }
end
class Sub < A
  include B
  def self.n = @@n
  def self.a = @@a
  def self.f = @@f
  def self.h = @@h
  def self.n_plus = @@n + 1
  def self.bump = @@n += 1
  def self.push = @@a << 3
  def self.pick(c) = c ? @@n : 0
  def self.loop_read
    i = 0
    while i < @@n
      i += 1
    end
    i
  end
end

%i[n a f h n_plus bump push loop_read].each do |m|
  begin
    p Sub.send(m)
  rescue RuntimeError => e
    puts "#{m}: #{e.message}"
  end
end
p Sub.pick(false)
begin
  p Sub.pick(true)
rescue RuntimeError => e
  puts "pick: #{e.message}"
end
