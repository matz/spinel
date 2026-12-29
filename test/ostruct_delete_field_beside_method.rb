require "ostruct"

class Custom
  def delete_field(key) = [:custom, key]
end

def receiver(obj, log)
  log << :receiver
  obj
end

def key(log)
  log << :key
  :name
end

[Custom.new, OpenStruct.new(name: "Ada")].each do |obj|
  log = []
  p receiver(obj, log).delete_field(key(log)), log
  begin
    p obj.delete_field(:name)
  rescue NameError => e
    p e.class
  end
end
