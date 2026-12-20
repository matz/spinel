# Array#freeze of the program's: the list a class body writes with .freeze is
# what that freeze returns, and CRuby defines nothing. Not grafted.
class Array
  def freeze = []
end
class K
  NAMES = %w[a].freeze
  NAMES.each { |n| class_eval "def #{n}; 1; end" }
end
p K.new.respond_to?(:a)
