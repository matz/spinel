# A question about a name one def under a run-time condition defines, in a
# class whose builtin superclass has a method of it: true whether or not the
# def ran, so it is not refused

class A < Array
  def size = 2 if ENV["SPINEL_TEST_UNSET_VARIABLE"]
end

p A.new([1]).respond_to?(:size), A.method_defined?(:size)
p A.new([1, 2, 3]).size
