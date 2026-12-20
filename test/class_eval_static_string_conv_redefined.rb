# A String's interpolation calls no conversion, so a String#to_s or
# String#upcase of the program's leaves a loop over a list of Strings grafted.
class String
  def to_s = "b"
end
class K
  %w[a].each { |n| class_eval "def #{n}; 1; end" }
end
p K.new.respond_to?(:a), K.new.respond_to?(:b)
class String
  def upcase = "zz"
end
class K2
  %w[c].each { |n| class_eval "def #{n}; 1; end" }
end
p K2.new.respond_to?(:c)
