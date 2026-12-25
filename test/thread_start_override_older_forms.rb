# A define_method in `class << Thread` overrides Thread.start, also when
# another class defines its own `send`. A def in a receiverless or self
# class_eval in a Thread reopening overrides Thread.fork.
class Other; def send = :other; end
p Other.new.send
class << Thread; define_method(:start) { |*a| :custom }; end
p Thread.start
class Thread; class_eval { def self.fork(*a) = :class_eval_fork }; end
p Thread.fork
