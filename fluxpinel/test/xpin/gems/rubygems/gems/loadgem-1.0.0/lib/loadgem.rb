# A gem with a place that spinel refuses: a load of a path that the
# program makes when it runs. The require of its second file has a name
# that the program makes too: the native part finds that file by the
# directories of the build, which the binary keeps in $LOAD_PATH.
%w[limit].each { |name| require "loadgem/#{name}" }

module Loadgem
  def self.run(path) = load(path)
end
