# Loaded after the package. As in CRuby, the class Random is extended with
# Random::Formatter and draws from the default generator. The package's
# forwarders, for compiled programs, would stand in front of the module.

class Random
  class << self
    %i[random_bytes hex base64 urlsafe_base64 uuid uuid_v4 uuid_v7 alphanumeric].each { |name| remove_method name }
  end
  extend Formatter
end
