# A define_method in `class << Thread` inside a plain begin overrides
# Thread.start, and a define_singleton_method there overrides Thread.fork.
begin
  class << Thread; define_method(:start) { |*a| :in_begin }; end
end
p Thread.start
begin
  Thread.define_singleton_method(:fork) { |*a| :fork_in_begin }
end
p Thread.fork
