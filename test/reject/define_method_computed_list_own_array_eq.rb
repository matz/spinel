# A loop over a computed list is refused where a search ahead of it runs the program's own Array#==
class Array
  def ==(other)
    self << :late
    false
  end
end
class C
  H = [[:early]]
  H.include?([:probe])
  H.flatten.each { |n| define_method(n) { true } }
end
p C.new.respond_to?(:late)
