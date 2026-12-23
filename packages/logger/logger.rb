# Logger -- a compact implementation of the stdlib Logger API: severities,
# level filtering, progname, a formatter proc (or the default
# "S, [time #pid] SEVERITY -- progname: message" line), blocks for lazy
# messages, and IO / file-name / nil destinations. The destination is a
# Logger::LogDevice, as CRuby's: it opens and rotates the file, and turns a
# write error into a warning.
require "monitor"

class Logger
  # Where a Logger writes: an IO or a file it opens by name, with the file's
  # rotation (shift_age as a count of old files kept, or "daily", "weekly",
  # "monthly"), write errors turned into a warning, and the header a file it
  # creates starts with. CRuby's logger/log_device.rb, and its period.rb for
  # the dates a rotation falls on.
  class LogDevice
    SiD = 24 * 60 * 60

    attr_reader :dev
    attr_reader :filename

    def initialize(log = nil, shift_age: nil, shift_size: nil, shift_period_suffix: nil,
                   binmode: false, reraise_write_errors: [], skip_header: false)
      @dev = @filename = @shift_age = @shift_size = @shift_period_suffix = nil
      @next_rotate_time = nil
      @binmode = binmode
      @reraise_write_errors = reraise_write_errors
      @skip_header = skip_header
      @mon = Monitor.new
      set_dev(log)
      set_file(shift_age, shift_size, shift_period_suffix) if @filename
    end

    # Writes the message to the device, rotating the file first when it is due.
    # An error in either is a warning, unless it is one of reraise_write_errors.
    def write(message)
      handle_write_errors("writing") do
        @mon.synchronize do
          if @shift_age && @dev.respond_to?(:stat)
            handle_write_errors("shifting") { check_shift_log }
          end
          handle_write_errors("writing") { @dev.write(message) }
        end
      end
    end

    # Closes the device; an error closing it is ignored.
    def close
      begin
        @mon.synchronize do
          @dev.close rescue nil
        end
      rescue Exception
        @dev.close rescue nil
      end
    end

    # Switches to another device (the file again, without an argument), closing
    # the file this one had open.
    def reopen(log = nil, shift_age: nil, shift_size: nil, shift_period_suffix: nil, binmode: nil)
      log ||= @filename if @filename
      @binmode = binmode unless binmode.nil?
      if log
        @mon.synchronize do
          if @filename && @dev
            @dev.close rescue nil # close only file opened by Logger
            @filename = nil
          end
          set_dev(log)
          set_file(shift_age, shift_size, shift_period_suffix) if @filename
        end
      end
      self
    end

    private

    MODE = File::WRONLY | File::APPEND
    MODE_TO_OPEN = MODE | File::BINARY
    MODE_TO_CREATE = MODE_TO_OPEN | File::CREAT | File::EXCL

    def set_dev(log)
      if log.respond_to?(:write) && log.respond_to?(:close)
        @dev = log
        if log.respond_to?(:path)
          path = log.path
          if path && File.exist?(path)
            @filename = path
          end
        end
      else
        @dev = open_logfile(log)
        @filename = log
      end
    end

    def set_file(shift_age, shift_size, shift_period_suffix)
      @shift_age = shift_age || @shift_age || 7
      @shift_size = shift_size || @shift_size || 1048576
      @shift_period_suffix = shift_period_suffix || @shift_period_suffix || "%Y%m%d"

      unless @shift_age.is_a?(Integer)
        base_time = @dev.respond_to?(:stat) ? @dev.stat.mtime : Time.now
        @next_rotate_time = next_rotate_time(base_time, @shift_age)
      end
    end

    def open_logfile(filename)
      begin
        dev = File.open(filename, MODE_TO_OPEN)
      rescue Errno::ENOENT
        create_logfile(filename)
      else
        dev.sync = true
        dev.binmode if @binmode
        dev
      end
    end

    def create_logfile(filename)
      begin
        logdev = File.open(filename, MODE_TO_CREATE)
        logdev.flock(File::LOCK_EX)
        logdev.sync = true
        logdev.binmode if @binmode
        add_log_header(logdev) unless @skip_header
        logdev.flock(File::LOCK_UN)
        logdev
      rescue Errno::EEXIST
        # file is created by another process
        open_logfile(filename)
      end
    end

    def handle_write_errors(mesg)
      yield
    rescue StandardError => e
      @reraise_write_errors.each { |klass| raise if klass === e }
      warn("log #{mesg} failed. #{e}")
    end

    def add_log_header(file)
      if file.size == 0
        file.write("# Logfile created on %s by %s\n" % [Time.now.to_s, Logger::ProgName])
      end
    end

    def check_shift_log
      if @shift_age.is_a?(Integer)
        # Note: always returns false if '0'.
        if @filename && (@shift_age > 0) && (@dev.stat.size > @shift_size)
          lock_shift_log { shift_log_age }
        end
      else
        now = Time.now
        if now >= @next_rotate_time
          @next_rotate_time = next_rotate_time(now, @shift_age)
          lock_shift_log { shift_log_period(previous_period_end(now, @shift_age)) }
        end
      end
    end

    def lock_shift_log
      retry_limit = 8
      retry_sleep = 0.1
      begin
        File.open(@filename, MODE_TO_OPEN) do |lock|
          lock.flock(File::LOCK_EX) # inter-process locking. will be unlocked at closing file
          if same_file?(lock, @dev)
            yield # log shifting
          else
            # log shifting failed; another process shifted the file already
            @dev.close rescue nil
            @dev = open_logfile(@filename)
          end
        end
        true
      rescue Errno::ENOENT
        # @filename file would not exist right after #rename and before #create_logfile
        if retry_limit <= 0
          warn("log rotation inter-process lock failed. #{$!}")
        else
          sleep retry_sleep
          retry_limit -= 1
          retry_sleep *= 2
          retry
        end
      end
    rescue StandardError
      warn("log rotation inter-process lock failed. #{$!}")
    end

    # CRuby asks File.identical? of the locked name and the open device; this
    # compares their stats (File.identical? here takes paths, not open files)
    def same_file?(lock, dev)
      a = File.stat(@filename)
      b = lock.stat
      c = dev.stat
      a.ino == b.ino && a.dev == b.dev && b.ino == c.ino && b.dev == c.dev
    end

    def shift_log_age
      (@shift_age - 3).downto(0) do |i|
        if File.exist?("#{@filename}.#{i}")
          File.rename("#{@filename}.#{i}", "#{@filename}.#{i + 1}")
        end
      end
      shift_log_file("#{@filename}.0")
    end

    def shift_log_period(period_end)
      suffix = period_end.strftime(@shift_period_suffix)
      age_file = "#{@filename}.#{suffix}"
      if File.exist?(age_file)
        # try to avoid filename crash caused by Timestamp change.
        idx = 0
        # .99 can be overridden; avoid too much file search with 'loop do'
        while idx < 100
          idx += 1
          age_file = "#{@filename}.#{suffix}.#{idx}"
          break unless File.exist?(age_file)
        end
      end
      shift_log_file(age_file)
    end

    def shift_log_file(shifted)
      stat = @dev.stat
      @dev.close rescue nil
      File.rename(@filename, shifted)
      @dev = create_logfile(@filename)
      mode, uid, gid = stat.mode, stat.uid, stat.gid
      begin
        File.chmod(mode, @filename) if mode
        mode = nil
        File.chown(uid, gid, @filename)
      rescue Errno::EPERM
        if mode
          # failed to chmod: nothing to do
        elsif uid
          uid = nil
          retry # to change gid only
        end
      end
      true
    end

    # The time a rotation by period falls due after `now`
    def next_rotate_time(now, shift_age)
      case shift_age
      when "daily", :daily
        t = Time.mktime(now.year, now.month, now.mday) + SiD
      when "weekly", :weekly
        t = Time.mktime(now.year, now.month, now.mday) + SiD * (7 - now.wday)
      when "monthly", :monthly
        t = Time.mktime(now.year, now.month, 1) + SiD * 32
        return Time.mktime(t.year, t.month, 1)
      when "now", "everytime", :now, :everytime
        return now
      else
        raise ArgumentError, "invalid :shift_age #{shift_age.inspect}, should be daily, weekly, monthly, or everytime"
      end
      if t.hour.nonzero? || t.min.nonzero? || t.sec.nonzero?
        hour = t.hour
        t = Time.mktime(t.year, t.month, t.mday)
        t += SiD if hour > 12
      end
      t
    end

    # The end of the period the file being rotated away holds
    def previous_period_end(now, shift_age)
      case shift_age
      when "daily", :daily
        t = Time.mktime(now.year, now.month, now.mday) - SiD / 2
      when "weekly", :weekly
        t = Time.mktime(now.year, now.month, now.mday) - (SiD * now.wday + SiD / 2)
      when "monthly", :monthly
        t = Time.mktime(now.year, now.month, 1) - SiD / 2
      when "now", "everytime", :now, :everytime
        return now
      else
        raise ArgumentError, "invalid :shift_age #{shift_age.inspect}, should be daily, weekly, monthly, or everytime"
      end
      Time.mktime(t.year, t.month, t.mday, 23, 59, 59)
    end
  end
end

class Logger
  VERSION = "1.7.0"
  ProgName = "logger.rb/v#{VERSION}"

  module Severity
    DEBUG = 0
    INFO = 1
    WARN = 2
    ERROR = 3
    FATAL = 4
    UNKNOWN = 5

    def self.coerce(severity)
      return severity if severity.is_a?(Integer)
      case severity.to_s.downcase
      when "debug" then DEBUG
      when "info" then INFO
      when "warn" then WARN
      when "error" then ERROR
      when "fatal" then FATAL
      when "unknown" then UNKNOWN
      else raise ArgumentError, "invalid log level: #{severity}"
      end
    end
  end
  include Severity

  SEV_LABEL = ["DEBUG", "INFO", "WARN", "ERROR", "FATAL", "ANY"]

  class Formatter
    attr_accessor :datetime_format

    def initialize
      @datetime_format = nil
    end

    def call(severity, time, progname, msg)
      t = @datetime_format ? time.strftime(@datetime_format) : time.strftime("%Y-%m-%dT%H:%M:%S.%6N")
      "#{severity[0]}, [#{t} ##{Process.pid}] #{severity.rjust(5)} -- #{progname}: #{msg2str(msg)}\n"
    end

    def msg2str(msg)
      if msg.is_a?(String)
        msg
      elsif msg.is_a?(Exception)
        "#{msg.message} (#{msg.class})"
      else
        msg.inspect
      end
    end
  end

  attr_accessor :progname, :formatter

  # the level, or the current Fiber's override of it (#with_level)
  def level
    o = @mon.synchronize { @level_override[Fiber.current] }
    o || @level
  end

  def initialize(logdev = nil, shift_age = 0, shift_size = 1048576, level: DEBUG,
                 progname: nil, formatter: nil, datetime_format: nil,
                 binmode: false, shift_period_suffix: "%Y%m%d",
                 reraise_write_errors: [], skip_header: false)
    @logdev = nil
    # one write at a time from several threads, as CRuby's LogDevice, and
    # reentrant, so a device or formatter that logs again does not deadlock
    @mon = Monitor.new
    if logdev && logdev != File::NULL
      @logdev = LogDevice.new(logdev, shift_age: shift_age, shift_size: shift_size,
                              shift_period_suffix: shift_period_suffix, binmode: binmode,
                              reraise_write_errors: reraise_write_errors, skip_header: skip_header)
    end
    @progname = progname
    @formatter = formatter
    @default_formatter = Formatter.new
    @default_formatter.datetime_format = datetime_format
    @level = 0
    @level_override = {}
    self.level = level
  end

  def level=(sev)
    @level = Severity.coerce(sev)
  end
  alias sev_threshold level
  alias sev_threshold= level=

  # The block runs with the level overridden to severity for the current
  # Fiber only, as CRuby's: other threads and fibers keep theirs. As in
  # CRuby, the Fiber keeps the level it had before the block as its override
  # afterwards. The block's value is carried in a local, not left as the
  # value of begin/ensure (see zlib.rb's GzipReader.open).
  def with_level(severity)
    key = Fiber.current
    prev = level
    sev = Severity.coerce(severity)
    # the Hash is shared between threads: its reads and writes take the
    # logger's monitor; the block runs outside it
    @mon.synchronize { @level_override[key] = sev }
    result = nil
    begin
      result = yield
    ensure
      @mon.synchronize { @level_override[key] = prev }
    end
    result
  end

  def datetime_format=(f)
    @default_formatter.datetime_format = f
  end

  def datetime_format
    @default_formatter.datetime_format
  end

  def debug?; level <= DEBUG; end
  def info?; level <= INFO; end
  def warn?; level <= WARN; end
  def error?; level <= ERROR; end
  def fatal?; level <= FATAL; end

  def debug!; @level = DEBUG; end
  def info!; @level = INFO; end
  def warn!; @level = WARN; end
  def error!; @level = ERROR; end
  def fatal!; @level = FATAL; end

  def add(severity, message = nil, progname = nil, &block)
    severity = UNKNOWN if severity.nil?
    return true if @logdev.nil? || severity < level
    progname = @progname if progname.nil?
    if message.nil?
      if block
        message = block.call
      else
        message = progname
        progname = @progname
      end
    end
    label = SEV_LABEL[severity] || "ANY"
    line = if @formatter
      @formatter.call(label, Time.now, progname, message)
    else
      @default_formatter.call(label, Time.now, progname, message)
    end
    write_dev(line)
    true
  end
  alias log add

  def debug(progname = nil, &block); add(DEBUG, nil, progname, &block); end
  def info(progname = nil, &block); add(INFO, nil, progname, &block); end
  def warn(progname = nil, &block); add(WARN, nil, progname, &block); end
  def error(progname = nil, &block); add(ERROR, nil, progname, &block); end
  def fatal(progname = nil, &block); add(FATAL, nil, progname, &block); end
  def unknown(progname = nil, &block); add(UNKNOWN, nil, progname, &block); end

  def <<(msg)
    @logdev&.write(msg)
  end

  # Without an argument a logger writing to a file it opened by name opens
  # that name again, as CRuby's does: the file may have been rotated away.
  def reopen(logdev = nil)
    @logdev&.reopen(logdev)
    self
  end

  def close
    @logdev&.close
  end

  private

  def write_dev(message)
    @mon.synchronize { @logdev.write(message) }
  end
end
