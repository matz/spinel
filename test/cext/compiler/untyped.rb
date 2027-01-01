require_relative "untyped"

def discard
  20.times { DataItem.new }
end

p DataItem.new.read
p DataItem.plain.read
item = DataItem.wrap("held".dup)
discard
GC.start
GC.start
p item.read
p DataItem.callbacks
begin
  item.check
rescue TypeError => e
  puts e.message
end
