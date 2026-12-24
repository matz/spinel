class K
  Pre = "puts"
  class_eval <<~RUBY
    def hi
      #{Pre}("x")
    end
  RUBY
end
K.new.hi
