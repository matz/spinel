# An outer list a to_a read hands on: `NAMES.to_a.clear` empties the list, and
# CRuby defines nothing. Not grafted.
module M
  NAMES = [:a, :b]
  NAMES.to_a.clear
  class K
    NAMES.each { |n| class_eval "def #{n}; 1; end" }
  end
end
p M::K.new.respond_to?(:a)
