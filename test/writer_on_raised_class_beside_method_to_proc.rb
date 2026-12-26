# A writer called on a rescued exception whose class only the run knows is the
# class's own, however the program makes a Proc of a Method elsewhere.
class First < StandardError
end
[First].each do |k|
  begin
    raise k
  rescue => e
    p e.class
  end
end
class Guarded < StandardError
  attr_accessor :code
end
class Other < StandardError
  attr_accessor :code
end
[Guarded, Other].each do |k|
  begin
    raise k
  rescue => e
    e.code = 1
    p e.code
  end
end
class Listed < StandardError
  attr_accessor :list
end
begin
  raise Listed
rescue StandardError => e
  e.method(:list=).to_proc.call(10)
  p e.list
end
