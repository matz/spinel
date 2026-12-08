# `rescue => @e` in a method of a reopened builtin class binds the
# exception to that value's instance variable.

class Array
  def first_error
    raise ArgumentError, "from #{size}"
  rescue => @e
    @e.message
  end

  def last_error = @e
end

a = [1, 2]
puts a.first_error
puts a.last_error.class
p [3].last_error
