# The first keyword can raise before a later one runs. A declared
# keyword reads the same value that the nil branch would use.
class Float
  def ==(x:, y:)
    puts :compare
    false
  end
end
def argument
  puts :arg
  1
end
def compare(v, z)
  v.==(x: 1/z, y: argument)
rescue ZeroDivisionError
  :caught
end
p compare(1.0, 0), compare(nil, 0)
p compare(1.0, 1), compare(nil, 1)
