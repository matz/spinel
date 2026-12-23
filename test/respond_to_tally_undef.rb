class Array
  undef_method :tally
end
p [1, 2].respond_to?(:tally)
