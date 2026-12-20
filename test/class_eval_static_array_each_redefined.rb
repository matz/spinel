# A program that gives Array an each of its own: a string class_eval in a
# loop over a list runs as that each runs the block, here not at all.
class Array
  def each = self
end

module Web
  NAMES = [:a].freeze
  class Conn
    NAMES.each { |n| class_eval "def #{n}; 1; end" }
  end
  class << self
    NAMES.each { |n| class_eval "def #{n}; 2; end" }
  end
end

class Own
  LIST = %w[b].freeze
  LIST.each { |n| class_eval "def #{n}; 3; end" }
  %w[c].each { |n| class_eval "def #{n}; 4; end" }
end

p Web::Conn.new.respond_to?(:a), Web.respond_to?(:a)
p Own.new.respond_to?(:b), Own.new.respond_to?(:c)
