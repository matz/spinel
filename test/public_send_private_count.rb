# public_send reaches no private Kernel function, whatever the count: a name
# known at run time raises NoMethodError, where send raises the ArgumentError
class Box; end

def try
  yield
rescue NoMethodError => e
  puts e.message
rescue ArgumentError => e
  puts e.message
end

%w[select load eval Integer].each do |n|
  try { Box.new.public_send(n) }
  try { Box.new.send(n) }
end
