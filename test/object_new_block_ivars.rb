# instance_eval and instance_exec on a plain Object: the block's instance
# variables are the object's.
o = Object.new
o.instance_eval { @z = 1; @w ||= 2; @z += 1; @a, @b = 5, 6 }
p o.instance_eval { [@z, @w, @a, @b, defined?(@z), defined?(@q), @q] }
o.instance_exec(9) { |v| @z = v }
p o.instance_variable_get(:@z), @z, o.instance_variables
def go
  q = Object.new
  q.instance_eval { @z = :in; [1, 2].each { |x| @k = x } }
  q.instance_eval { [@z, @k] }
end
p go, @z
p Object.new.instance_eval { @t = 3; @t }, @t
s = Object.new
def s.x = @x
s.instance_eval { @x = 4 }
p s.x
o.instance_variable_set(:@y, 5)
p o.instance_eval { @y }
