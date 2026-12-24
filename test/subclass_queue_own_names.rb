# A program's own classes by the names builtins/queue.rb once gave its own
# are ordinary classes.
class SpinelQueue
end
class Child < SpinelQueue
end
class SpinelSizedQueue
end
class Child2 < SpinelSizedQueue
end
p SpinelQueue, Child.superclass, Child.ancestors.first(2), Child2.superclass
p Child.new.class.superclass
class Jobs < Queue
end
p Jobs.superclass, Jobs.new([1]).pop, Child.superclass
