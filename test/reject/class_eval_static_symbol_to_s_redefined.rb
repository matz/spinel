# Symbol#to_s of the program's: the text's `#{n}` runs it, and CRuby defines b.
# Not grafted.
class Symbol
  def to_s = "b"
end
module M
  NAMES = [:a].freeze
  class K
    NAMES.each { |n| class_eval "def #{n}; 1; end" }
  end
end
p M::K.new.respond_to?(:a), M::K.new.respond_to?(:b)
