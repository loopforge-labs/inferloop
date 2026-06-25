// Copyright (C) 2026 InferLoopLabs
// SPDX-License-Identifier: AGPL-3.0-only

#include "runtime_core/comm_def.h"

#include <fstream>
#include <unistd.h>

#include "runtime_core/project_macros.h"
#include "runtime_core/log.h"

#include "runtime_core/app_manager.h"
#include "runtime_core/configure/yaml_configure.h"

std::int32_t runtime::YamlConfigure::getProfileStr(const char* keyName, RuntimeString& value) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileStr: null key name");
        return -1;
    }
    
    return getProfileStr(detail::DEFAULT_SECTION, keyName, value);
}

std::int32_t runtime::YamlConfigure::setProfileStr(const char* keyName, const RuntimeString& value) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("setProfileStr: null key name");
        return -1;
    }
    
    return setProfileStr(detail::DEFAULT_SECTION, keyName, value);
}

std::int32_t runtime::YamlConfigure::getProfileStr(const char* sectionName, const char* keyName, RuntimeString& value) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!sectionName || !keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileStr: null section or key name");
        return -1;
    }
    
    if (RUNTIME_CORE_UNLIKELY(sectionName[0] == '\0' || keyName[0] == '\0'))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getProfileStr: empty section or key name");
        return -1;
    }
    
    try
    {
        YAML::Node root = YAML::LoadFile(runtime::YamlConfigure::getConfigFileName());
        if (!root || !root[sectionName] || !root[sectionName].IsMap())
            return -1;
        auto node = root[sectionName][keyName];
        if (!node || !node.IsScalar())
            return -1;
        
        // Optimize string conversion (avoid intermediate variable if possible)
        // Note: isEmpty string is a valid configuration value, so don't check s.empty()
        auto s = node.as<std::string>();
        value.Assign(s.c_str(), s.size());
        return 0;
    }
    catch (const YAML::Exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("YAML error in getProfileStr: {}", e.what());
        return -1;
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error in getProfileStr: {}", e.what());
        return -1;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Unknown error in getProfileStr");
        return -1;
    }
}

std::int32_t runtime::YamlConfigure::setProfileStr(const char* sectionName, const char* keyName, const RuntimeString& value) noexcept
{
    // Validate input parameters
    if (RUNTIME_CORE_UNLIKELY(!sectionName || !keyName))
    {
        RUNTIME_CORE_RUN_INFO_LOG("setProfileStr: null section or key name");
        return -1;
    }
    
    if (RUNTIME_CORE_UNLIKELY(sectionName[0] == '\0' || keyName[0] == '\0'))
    {
        RUNTIME_CORE_RUN_INFO_LOG("setProfileStr: empty section or key name");
        return -1;
    }
    
    try
    {
        YAML::Node root;
        try
        {
            root = YAML::LoadFile(getConfigFileName());
        }
        catch (const YAML::Exception&)
        {
            // File doesn't exist or is invalid - create new root
            root = YAML::Node(YAML::NodeType::Map);
        }
        
        if (!root.IsMap())
            root = YAML::Node(YAML::NodeType::Map);

        if (!root[sectionName] || !root[sectionName].IsMap())
            root[sectionName] = YAML::Node(YAML::NodeType::Map);
        root[sectionName][keyName] = std::string(value.c_str());

        // Write through a unique temporary file before replacing the target.
        std::string configFile = getConfigFileName();
        
        // Use PID to prevent race condition between processes
        std::string tmpFile = configFile + ".tmp." + std::to_string(::getpid());
        
        // Use RAII scope for automatic file closure
        {
            std::ofstream ofs(tmpFile, std::ios::trunc);
            if (!ofs.is_open())
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to open temp config file: {}", tmpFile);
                return -1;
            }
            
            ofs << root;
            
            // Check stream state before close
            if (!ofs.good())
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to write config to temp file: {}", tmpFile);
                ofs.close();  // Explicit close before remove
                // Check std::remove() return value
                if (std::remove(tmpFile.c_str()) != 0)
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Failed to remove temp file: {}, errno: {}", tmpFile, errno);
                }
                return -1;
            }
            
            // Explicit close and check
            ofs.close();
            if (ofs.fail())
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to close temp config file: {}", tmpFile);
                // Check std::remove() return value
                if (std::remove(tmpFile.c_str()) != 0)
                {
                    RUNTIME_CORE_RUN_ERROR_LOG("Failed to remove temp file: {}, errno: {}", tmpFile, errno);
                }
                return -1;
            }
        }  // ofstream destructor guarantees file is closed here
        
        // Atomic rename on the retained Linux runtime.
        if (std::rename(tmpFile.c_str(), configFile.c_str()) != 0)
        {
            [[maybe_unused]] const int rename_errno = errno;
            RUNTIME_CORE_RUN_ERROR_LOG("Failed to rename temp config file: {} -> {}, errno: {}", 
                             tmpFile, configFile, rename_errno);
            // Check std::remove() return value
            if (std::remove(tmpFile.c_str()) != 0)
            {
                RUNTIME_CORE_RUN_ERROR_LOG("Failed to remove temp file: {}, errno: {}", tmpFile, errno);
            }
            return -1;
        }
        
        return 0;
    }
    catch (const YAML::Exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("YAML error in setProfileStr: {}", e.what());
        return -1;
    }
    catch (const std::exception& e)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Error in setProfileStr: {}", e.what());
        return -1;
    }
    catch (...)
    {
        RUNTIME_CORE_RUN_ERROR_LOG("Unknown error in setProfileStr");
        return -1;
    }
}

std::string runtime::YamlConfigure::getConfigFileName() noexcept
{
    // Check AppMng instance before use
    auto* appMng = runtime::AppManager::Instance();
    if (RUNTIME_CORE_UNLIKELY(!appMng))
    {
        RUNTIME_CORE_RUN_INFO_LOG("getConfigFileName: AppMng instance not initialized");
        return "";
    }
    
    // Format is noexcept - it handles all exceptions internally
    runtime::RuntimeString name;
    name.Format("{}/conf/{}.yaml", 
                appMng->getWorkRoot().c_str(),
                appMng->getProcessName().c_str());
    return name;
}
