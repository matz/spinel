# the EWOULDBLOCK names of the EAGAIN classes of IO
p IO::EWOULDBLOCKWaitReadable, IO::EAGAINWaitReadable.ancestors.include?(IO::WaitReadable)
p IO::EWOULDBLOCKWaitWritable
