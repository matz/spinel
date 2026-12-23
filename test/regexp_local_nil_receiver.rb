# A Regexp local a condition leaves nil holds nil, not a pattern: as the
# receiver it answers as nil does, and handed to a String method it is the
# TypeError CRuby raises for nil.
def try
  yield
rescue NoMethodError, TypeError => e
  puts "#{e.class}: #{e.message}"
end

def receiver(flag, s)
  re = /a/ if flag
  try { p(re !~ s) }
  try { p(re =~ s) }
  try { p re.match?(s) }
  try { p re.match(s) }
  try { p re.source }
end

def argument(flag, s)
  re = /a/ if flag
  try { p s.match?(re) }
  try { p s.match(re) }
  try { p(s =~ re) }
  try { p s.sub(re, "x") }
  try { p s.gsub(re, "x") }
  try { p s.scan(re) }
  try { p s.index(re) }
  try { p s.rindex(re) }
  try { p s.start_with?(re) }
  try { p s[re] }
end

def split(flag, s)
  re = / / if flag
  p s.split(re)
  p s.split(re, 2)
end

def built(flag, s)
  re = Regexp.new("b") if flag
  try { p(re !~ s) }
  try { p re.match?(s) }
  try { p s.gsub(re, "x") }
end

[false, true].each do |flag|
  receiver(flag, "ab")
  argument(flag, "ab")
  split(flag, "a b  c")
  built(flag, "ab")
end
