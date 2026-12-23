# Hash#<=> treats a yielding reopened Hash#== result by Ruby truthiness.
class Hash
  def ==(other)
    if block_given?
      yield
    else
      0
    end
  end
end

p({x: 1} <=> {y: 2})
