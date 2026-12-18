begin
  class Class
    class << self
      alias saved definitely_missing_name
    end
  end
rescue NameError => e
  p e.message, e.name, e.receiver.equal?(Class.singleton_class)
end
