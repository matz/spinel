# spinel: gc-stress
# Boxed instance_variables on main, a user class, and a Class value with enough
# variables to grow the result Array across collections.
@m0 = 0; @m1 = 1; @m2 = 2; @m3 = 3; @m4 = 4; @m5 = 5
@m6 = 6; @m7 = 7; @m8 = 8; @m9 = 9; @m10 = 10; @m11 = 11
instance_variable_set("@md#{ARGV.size}", 99)
p instance_variables

class Box
  @c0 = 0; @c1 = 1; @c2 = 2; @c3 = 3; @c4 = 4; @c5 = 5
  @c6 = 6; @c7 = 7; @c8 = 8; @c9 = 9; @c10 = 10; @c11 = 11

  def initialize
    @v0 = 0; @v1 = 1; @v2 = 2; @v3 = 3; @v4 = 4; @v5 = 5
    @v6 = 6; @v7 = 7; @v8 = 8; @v9 = 9; @v10 = 10; @v11 = 11
  end
end

b = Box.new
b.instance_variable_set("@vd#{ARGV.size}", 42)
items = [self, b, Box]
items.each { |x| p x.instance_variables }
