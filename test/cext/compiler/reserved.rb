require_relative "reserved"
IO.pipe do |r, w|
  [0, 1, 2, r.fileno, w.fileno].each do |fd|
    p Reserved.reserved(fd), Reserved.via_macro(fd)
  end
end
