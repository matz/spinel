def install
  Exception.class_eval do
    def self.from_doc(m) = new(m)
  end
end

def check
  p Exception.respond_to?(:from_doc)
  p Exception.from_doc("bad").message
rescue NoMethodError => e
  p e.name
end

check
p install
check

def add_reason
  StandardError.module_eval do
    def self.reason(s) = new(s).message
  end
end
p add_reason, StandardError.reason("why")
