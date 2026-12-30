# Thread#group: Default, the group a thread was added to
p Thread.current.group.equal?(ThreadGroup::Default)
gate = Queue.new
t = Thread.new { gate.pop }
p t.group.equal?(ThreadGroup::Default), t.group.enclosed?
g = ThreadGroup.new
g.add(t)
p t.group.equal?(g), g.list == [t]
ThreadGroup::Default.add(t)
p t.group.equal?(g), t.group.equal?(ThreadGroup::Default)
gate << 1
t.join
p t.group.class
p t.respond_to?(:group)
other = Thread.new { gate.pop }
g.add(other)
gate << 1
other.join
p other.group.equal?(g), g.list.empty?
begin
  other.group(1)
rescue ArgumentError => e
  puts e.message
end
