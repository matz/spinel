def first(value) = value&.first
def keyword_first(value:) = value&.first
def forwarded(value) = keyword_first(value: value)
def run(fill)
  h = nil
  [7].each { |x| (h ||= []) << x } if fill
  p h&.first, first(h), forwarded(h)
end
run(true)
run(false)

class Settings < Hash
end
def option(settings) = settings&.fetch(:mode)
settings = Settings.new
settings[:mode] = :ready
p option(nil), option(settings)
