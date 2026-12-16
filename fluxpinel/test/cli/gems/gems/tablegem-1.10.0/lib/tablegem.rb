require "tablegem/version"
require "tablegem-dep"

module Tablegem
  def self.report = [VERSION, TablegemDep::NAME]
end
