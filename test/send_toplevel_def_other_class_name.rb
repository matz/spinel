def default = :top
p [3, "s"].map { |v| v.send(:default) }
