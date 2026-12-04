# A boxed Class value whose class does not define first, last, length,
# count or join raises NoMethodError, as CRuby does; a class method of the
# name is called, and Hash[] stays the class's own.

class Keys
  def self.first = :own_first
  def self.length = :own_length
end

class Plain
end

vals = [Keys, Plain, String, [1, 2]]

%i[first last length size count join sum].each do |m|
  r = vals.map do |v|
    v.public_send(m)
  rescue NoMethodError
    :no_method
  end
  puts "#{m}: #{r.inspect}"
end

vals.each do |v|
  p v.first
rescue NoMethodError => e
  p e.message
end

vals.each do |v|
  p v.length
rescue NoMethodError => e
  p e.message
end

p [Hash, Plain].first[[[1, 2]]]
