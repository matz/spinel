# A define_method in `class << Thread` overrides Thread.start, also inside a
# plain begin, and also when another class defines its own `send`.
class Other; def send = :other; end
p Other.new.send
class << Thread; define_method(:start) { |*a| :custom }; end
p Thread.start
begin
  class << Thread; define_method(:start) { |*a| :in_begin }; end
end
p Thread.start
begin
  Thread.define_singleton_method(:fork) { |*a| :fork_in_begin }
end
p Thread.fork
