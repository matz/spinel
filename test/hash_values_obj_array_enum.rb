class Job
  attr_reader :id, :pid, :pgid, :command
  def initialize(id:, pid:, pgid:, command:)
    @id, @pid, @pgid, @command = id, pid, pgid, command
    @status = :running
  end
  def running? = @status == :running
  def stopped? = @status == :stopped
  def done? = @status == :done
  def finish = @status = :done
end
class JobManager
  def self.instance
    @instance ||= new
  end
  def initialize
    @jobs = {}
  end
  def add(pid:, pgid:, command:)
    id = (@jobs.keys.max || 0) + 1
    job = Job.new(id: id, pid: pid, pgid: pgid, command: command)
    @jobs[id] = job
    job
  end
  def active
    @jobs.values.reject(&:done?)
  end
  def find_job(spec)
    case spec
    when /\A%(\d+)\z/ then @jobs[$1.to_i]
    when /\A\?(.+)\z/ then @jobs.values.find { |j| j.command.include?($1) }
    else @jobs.values.find { |j| j.pid == spec.to_i }
    end
  end
  def recent
    @jobs.values.last(2).reverse
  end
  def live_count
    @jobs.values.count { |j| j.running? || j.stopped? }
  end
end
m = JobManager.instance
m.add(pid: 10, pgid: 10, command: "sleep 1")
j = m.add(pid: 11, pgid: 11, command: "cat")
p m.find_job("?cat")&.pid
p m.find_job("%1")&.pid
p m.recent.map(&:id)
p m.live_count
j.finish
p m.active.find(&:done?)&.pid
active_jobs = m.active
p active_jobs.any?
p JobManager.instance.active.count.to_s
# a block that changes the array it walks sees its own change, as on any Array
live = { 1 => Job.new(id: 1, pid: 20, pgid: 20, command: "a"), 2 => Job.new(id: 2, pid: 21, pgid: 21, command: "b") }.values
p live.count { live.clear; true }
p live.size
