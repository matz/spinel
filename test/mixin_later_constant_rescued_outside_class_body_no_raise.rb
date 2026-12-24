begin
  class K; include Later; end
rescue NameError => e
  puts e.message
end
module Later; end
p K.include?(Later)
