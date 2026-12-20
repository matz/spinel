class << Thread
  define_method(:start) { :custom }
end

class Thread
  private_class_method :new, :fork
end

p Thread.start
begin
  Thread.fork { 1 }
rescue NoMethodError => e
  p e.name
end
