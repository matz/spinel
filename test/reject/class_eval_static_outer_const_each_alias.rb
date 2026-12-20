# An outer list whose each's value is taken: `NAMES.each { }.clear` empties
# the list, and CRuby defines nothing. Not grafted.
module M
  NAMES = [:a, :b]
  class Pre
    NAMES.each { |n| n }.clear
  end
  class K
    NAMES.each { |n| class_eval "def #{n}; 1; end" }
  end
end
p M::K.new.respond_to?(:a)
