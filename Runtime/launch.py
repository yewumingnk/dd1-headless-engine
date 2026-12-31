"""Single portable JSONL entry. No UI, art or historical workspace imports."""
from pathlib import Path
import sys,os,runpy,argparse
ROOT=Path(__file__).resolve().parent
parser=argparse.ArgumentParser()
parser.add_argument('--test',action='store_true',help='isolated test supervisor')
parser.add_argument('--state-dir',type=Path,help='explicit owned save directory; default package/state')
parser.add_argument('--test-state-dir',type=Path,help='optional separate directory for test checkpoints; normal slots remain in state-dir')
parser.add_argument('--io-audit',type=Path,help='optional diagnostic path for this process tree')
parser.add_argument('--deny-root',action='append',default=[],type=Path,help='optional diagnostic forbidden root')
parser.add_argument('--worker',action='store_true',help=argparse.SUPPRESS)
parser.add_argument('--lab',action='store_true',help=argparse.SUPPRESS)
args,tail=parser.parse_known_args()
if not sys.flags.isolated or not sys.flags.no_site or not sys.flags.dont_write_bytecode:raise SystemExit('use start.cmd or python -I -S -B -X utf8 launch.py')
state=args.state_dir or Path(os.environ.get('DD1_INTERFACE89_STATE',str(ROOT/'state')))
state=state.resolve();state.mkdir(parents=True,exist_ok=True);os.environ['DD1_INTERFACE89_STATE']=str(state)
if args.test_state_dir:
 args.test_state_dir=args.test_state_dir.resolve();args.test_state_dir.mkdir(parents=True,exist_ok=True);os.environ['DD1_INTERFACE89_TEST_STATE']=str(args.test_state_dir)
if args.io_audit:os.environ['DD1_INTERFACE89_AUDIT']=str(args.io_audit.resolve())
if args.deny_root:os.environ['DD1_INTERFACE89_DENY']=os.pathsep.join(str(x.resolve())for x in args.deny_root)
sys.path[:0]=[str(ROOT/'gateway'),str(ROOT/'engine/app')]
from audit_io import install
install(ROOT,state)
if sum([args.test,args.worker,args.lab])>1:raise SystemExit('choose one entry mode')
if not args.worker and tail:raise SystemExit('unexpected arguments')
module='worker'if args.worker else 'lab'if args.lab else 'dev'if args.test else 'host'
sys.argv=[str(ROOT/'gateway'/(module+'.py')),*tail]
runpy.run_module(module,run_name='__main__')

