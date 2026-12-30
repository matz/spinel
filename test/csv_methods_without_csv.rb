def later
  Object.module_eval do
    def to_csv = :written
    def parse_csv = :read
  end
end
def probe(v)
  p [v.respond_to?(:to_csv), v.respond_to?(:parse_csv)]
end
probe([])
probe("x")
later
probe([])
probe("x")
p [].to_csv, "x".parse_csv
