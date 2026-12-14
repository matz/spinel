def build
  value = nil
  [7].each { |v| (value ||= []) << v }
  value
end
def first(value) = value&.first
def hop0 = hop1
def hop1 = hop2
def hop2 = hop3
def hop3 = hop4
def hop4 = hop5
def hop5 = hop6
def hop6 = hop7
def hop7 = hop8
def hop8 = build
p first(hop0)
