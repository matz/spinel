# A program's own Thread.start, defined in a Thread reopening with
# define_singleton_method, by a def in Thread.singleton_class.class_eval, or
# by define_method on Thread.singleton_class, answers the call. Thread.fork
# still makes a thread.
class Thread
  define_singleton_method(:start) { |*a, &b| :reopened }
end
p Thread.start { 1 }
Thread.singleton_class.class_eval do
  def start(*a, &b) = :class_eval_def
end
p Thread.start { 1 }
Thread.singleton_class.define_method(:start) { |*a, &b| b.call + a.sum }
p Thread.start(1, 2) { 10 }
p Thread.fork { 7 }.value
class Job; define_method(:start) { :job }; end
p Job.new.start
