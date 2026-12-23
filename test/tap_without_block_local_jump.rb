# tap with no block, or with a block argument that is nil, raises
# LocalJumpError after its receiver is evaluated. to_enum on an Object
# that has no each makes its Enumerator, which raises when it is walked.
def t
  r = yield
  puts r.class
rescue Exception => e
  puts "#{e.class}: #{e.message}"
end

pr = nil
t { 1.tap }
t { "s".tap }
t { [1].tap }
t { {a: 1}.tap }
t { nil.tap }
t { :a.tap }
t { 1.tap(&pr) }
t { 1.tap(&nil) }
n = 0
t { (n += 1).tap }
p n

t { Object.new.to_enum }
t { Object.new.to_enum.size }
t { Object.new.to_enum.map }
t { Object.new.to_enum.each_slice(2) }
t { Object.new.to_enum.next }
t { Object.new.to_enum.to_a }
