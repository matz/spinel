# CSV::VERSION, which a library reads to choose between the csv of Ruby 1.8
# and later ones.
require "csv"
p CSV.const_defined?(:VERSION), defined?(CSV::VERSION)
p CSV::VERSION.is_a?(String), CSV::VERSION.split(".").first.to_i >= 3
