class Array; def max = :mymax; end
class Own; attr_reader :max; def initialize; @max = 3; end; end
objs = [Own.new, [3, 1, 2]]
objs.each { |o| p o.max { |a, b| a <=> b } rescue p $!.class }
