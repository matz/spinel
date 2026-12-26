# The `random:` of Array#sample, #shuffle and #shuffle!, spliced by the parser
# for a program that passes one. CRuby draws each index from the generator's
# own `rand(limit)` when it is no Random: a class's, or a module's such as
# SecureRandom. The analysis wraps the keyword's value in this method
# (desugar_random_draws) in a program that has a `rand` of its own, and the
# runtime asks the Proc for each index. A Random is handed on as it is.
def __sp_random_draws(generator)
  return generator if generator.is_a?(Random)

  lambda do |limit|
    drawn = generator.rand(limit)
    raise TypeError, "no implicit conversion of nil into Integer" if drawn.nil?

    index = drawn.to_int
    raise RangeError, "random number too small #{index}" if index < 0
    raise RangeError, "random number too big #{index}" if index >= limit

    index
  end
end
