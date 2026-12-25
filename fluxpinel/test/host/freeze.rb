# freeze of an object of the kernel (test/kernel/app.rb) by a script: the
# object is frozen for the script and for the code of the kernel, and a
# writer raises.

def err
  yield
rescue => e
  puts "#{e.class}: #{e.message}"
end

pr = FxKernel.record_pair
p pr.frozen?
p pr.freeze.equal?(pr), pr.frozen?
err { pr.right = "u" }
err { pr.public_send(:left=, [9]) }
p pr.left, pr.right

# another object of the class is not frozen
other = FxKernel.record_pair
other.right = "u"
p other.right, other.frozen?

# a method of the kernel that stores an instance variable
s = FxKernel.shape("sq", 2)
s.freeze
p s.frozen?
begin
  FxKernel.grow(s)
rescue FrozenError => e
  p e.class, e.receiver.equal?(s)
end
