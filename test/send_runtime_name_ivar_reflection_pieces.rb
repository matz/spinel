class Box
  def initialize; @v = 5; end
end

def reflect(o, kind, *args)
  o.public_send("instance#{kind}", *args)
end

def joined(o, tail, *args)
  o.public_send("instance" + tail, *args)
end

b = Box.new
p reflect(b, "_variables")
p joined(b, "_variable_get", :@v)
p reflect(b, "_variable_defined?", :@w)
