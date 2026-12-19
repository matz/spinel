def stop(at) = at < 0 ? nil : at
def slice_at(name, at) = name.slice(stop(at))
[nil, "hello", [1, 2, 3], {2 => :a}].each do |name|
  [2, -1].each do |at|
    begin
      p slice_at(name, at)
    rescue NoMethodError, TypeError => e
      p [e.class, e.message]
    end
  end
end
