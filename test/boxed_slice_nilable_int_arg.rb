# `slice` on a value that may be any of several types, with an Integer
# argument that may be nil: the argument was converted to an Integer before
# the receiver was asked, so a nil argument raised TypeError even where the
# receiver has no slice (NoMethodError) or takes the nil as a key (a Hash).

def stop(at) = at < 0 ? nil : at
def slice_at(name, at) = name.slice(stop(at))
def slice_len(name, at) = name.slice(stop(at), 2)

def try
  p yield
rescue NoMethodError, TypeError => e
  p e.class
  puts e.message
end

[2, -1].each do |at|
  try { slice_at(nil, at) }
  try { slice_at(5, at) }
  try { slice_at("hello", at) }
  try { slice_at([10, 20, 30, 40], at) }
  try { slice_at({ 2 => :two, nil => :none }, at) }
  try { slice_len(nil, at) }
  try { slice_len("hello", at) }
  try { slice_len([10, 20, 30, 40], at) }
end
