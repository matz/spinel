# A method whose `if block_given?` arm yields inside a Thread body is
# emitted as one function that takes the block as a proc. Both arms are
# live in it, so it answers the Array of the one and the Symbol of the
# other, typed after the method was lowered.
def run
  if block_given?
    Thread.new { yield 5 }.value
    []
  else
    :none
  end
end

p run { |x| x }
p run
