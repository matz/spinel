def show(r)
  p [r.encoding.name, r.options, r.source.bytes, r.inspect, r.to_s.bytes]
end

show(Regexp.new("\xff".b))
show(Regexp.new("é".b, Regexp::IGNORECASE))
show(Regexp.new("ascii".b))
show(Regexp.new("é"))
values = {bytes: "\xfe".b, other: /abc/}
show(Regexp.new(values[:bytes]))
show(Regexp.new(values[:bytes], Regexp::MULTILINE))
show(Regexp.new(*["\xfd".b]))

def build(args)
  Regexp.new(*args)
end
show(build(["\xfc".b, 1]))

def via_class(klass, source)
  klass.new(source)
end
p via_class(Regexp, "\xfb".b).encoding.name
