# `rescue m::Err` with m a value, where classes in several scopes are named
# Err: the list's class is the one m holds, looked up when an exception
# reaches the clause.
class Err < StandardError; end
module Ext; class Err < StandardError; end; end
module Oth; class Err < StandardError; end; end
class None; end
def tr(x)
  puts "read"
  x
end

m = Ext
begin
  raise Ext::Err, "one"
rescue m::Err => e
  p e
end
begin
  raise Oth::Err, "two"
rescue tr(Ext)::Err
  puts "ext"
rescue tr(Oth)::Err => e
  p e
end
def go(m)
  yield
rescue TypeError, m::Err => e
  e.class
end
p go(Ext) { raise Ext::Err }, go(Oth) { raise TypeError }
begin
  go(Ext) { raise Oth::Err }
rescue => e
  p e.class
end
begin
  begin
    raise "plain"
  rescue tr(None)::Err
    puts "none"
  end
rescue NameError => e
  puts e.message
end
begin
  puts "no exception"
rescue tr(Ext)::Err
end
n = 0
begin
  n += 1
  raise Ext::Err if n < 3
  p n
rescue *[Oth::Err], tr(Ext)::Err
  retry
end
