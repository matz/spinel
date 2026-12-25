# An evaluated text that extends the class: a call after it can reach an autoload's name

module Reads
  def read(name) = $log << [name, Texts::Late.name]
end

$log = []

module Texts
  autoload :Late, File.expand_path("autoload_class_body_text/late", __dir__)

  class Whole
    ["extend Reads"].each { |t| class_eval "def one = 1\n#{t}" }
    read :whole
  end

  $log << :between

  class Named
    %w[extend].each { |m| class_eval "def two = 2; #{m} Reads" }
    read :named
  end
end
p $log
