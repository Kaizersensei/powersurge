// Graphite. Read once before a lab can change the working directory.
std::string portable_data;
const char* terrain_renderer="mesh";
bool bitmap_collision=false;

std::string trimmed(std::string s){
 auto first=s.find_first_not_of(" \t\r\n");
 if(first==std::string::npos)return {};
 return s.substr(first,s.find_last_not_of(" \t\r\n")-first+1);
}

void portable_startup(const fs::path& base){
 auto data=base/"userdata";
 if(link(data))throw std::runtime_error("Portable userdata cannot be a link");
 fs::create_directories(data);
 if(!fs::is_directory(data)||link(data))throw std::runtime_error("A writable userdata folder is required beside PowerSurge");
 for(const char* sub:{"cache","editor-shell","authoring","session-data","progress","PowerSurge-labs-v1"}){
  if(link(data/sub))throw std::runtime_error("Portable data subfolder cannot be a link: "+std::string(sub));
 }
 fs::path probe=data/("write-probe-"+ps::project::stamp());
 if(!fs::create_directory(probe))
  throw std::runtime_error("Portable userdata must be writable: "+data.u8string());
 fs::remove(probe);
 portable_data=data.u8string();
 // The engine and the existing lab adapters share these internal paths.
 env("OPENSURGE_USER_PATH",portable_data);
 env("BSL_PROGRESS_PATH",(data/"progress"/"slot1.bsp").u8string());
 env("BOR_SESSION_DATA_PATH",(data/"session-data"/"slot1.bsl").u8string());
 const auto file=base/"powersurge.ini";
 terrain_renderer="mesh";
 bitmap_collision=false;
 if(link(file))throw std::runtime_error("Linked powersurge.ini refused");
 if(!fs::exists(file))return;
 if(!fs::is_regular_file(file))throw std::runtime_error("powersurge.ini must be a regular file");
 auto bytes=read(file,65536);
 if(bytes.size()!=fs::file_size(file))throw std::runtime_error("Cannot read powersurge.ini completely");
 if(bytes.compare(0,3,"\xef\xbb\xbf")==0)bytes.erase(0,3);
 std::istringstream input(bytes);
 std::string line;
 bool performance=false;
 while(std::getline(input,line)){
  line=trimmed(line.substr(0,line.find_first_of(";#")));
  if(line.empty())continue;
  if(line[0]=='['){performance=line=="[performance]";continue;}
  if(!performance)continue;
  auto equals=line.find('=');
  if(equals==std::string::npos)continue;
  auto key=trimmed(line.substr(0,equals));
  auto value=trimmed(line.substr(equals+1));
  if(key=="terrain_renderer"){
   if(value=="mesh")terrain_renderer="mesh";
   else if(value=="direct")terrain_renderer="direct";
   else if(value=="legacy")terrain_renderer="legacy";
   else throw std::runtime_error("powersurge.ini: terrain_renderer must be legacy, mesh or direct");
  }
  if(key=="collision"){
   if(value=="cached")bitmap_collision=false;
   else if(value=="bitmap")bitmap_collision=true;
   else throw std::runtime_error("powersurge.ini: collision must be cached or bitmap");
  }
 }
}
fs::path lab_storage_root(){
 auto root=run.exe.parent_path()/"userdata";
 if(link(root))throw std::runtime_error("Linked portable storage refused");
 return root/"PowerSurge-labs-v1";
}
