# What a builtin operator or a conversion answers ("job" + n.to_s, an
# object_id's to_s) is no Class: a Hash keyed by it does not read back as
# possibly one, so a call on the Hash's value (Settings#param) runs that
# value's method, and leaves the class macro of the same name to its calls
# in class bodies.

class Settings
  attr_reader :params

  def initialize(owner)
    @owner = owner
    @params = {}
  end

  def param(name, type)
    @params[name] = type
  end
end

module Configurable
  def settings_map
    @settings_map ||= {}
  end

  def settings(owner)
    map = settings_map
    map[owner] = Settings.new(owner) unless map[owner]
    map[owner]
  end

  def param(name, type)
    settings(self.name).param(name, type)
    attr_accessor(name)
  end
end

class Job
  extend Configurable

  param :path, :string
  param :size, :integer
end

job = Job.new
job.path = "/tmp"
job.size = 3
puts job.path, job.size
p Job.settings("Job").params
p Job.settings("Job" + 1.to_s).params
p Job.settings("%s-%d" % ["Job", 2]).params
p [Job].map { |k| k.settings(k.name || k.object_id.to_s).params.size }
p Job.settings(job.object_id.to_s).params
