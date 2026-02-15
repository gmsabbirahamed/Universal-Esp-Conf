// ============ Global Variables ============
let configData = null;
let updateInterval = null;

// ============ Initialize on Page Load ============
document.addEventListener('DOMContentLoaded', function() {
    console.log('🚀 Config portal loaded');
    
    // Load initial configuration
    loadConfig();
    
    // Set up form submission
    document.getElementById('configForm').addEventListener('submit', function(e) {
        e.preventDefault();
        saveConfig();
    });
    
    // Set up file input for OTA
    document.getElementById('firmwareFile').addEventListener('change', function(e) {
        const fileName = this.files[0] ? this.files[0].name : '';
        document.getElementById('fileName').textContent = fileName;
        console.log('📁 Selected file:', fileName);
    });
    
    // Update status every 2 seconds
    updateInterval = setInterval(updateStatus, 2000);
    
    // Add restart confirmation
    document.querySelector('button[onclick="restartDevice()"]').addEventListener('click', function(e) {
        e.preventDefault();
        restartDevice();
    });
    
    // Add exit confirmation
    document.querySelector('button[onclick="exitConfig()"]').addEventListener('click', function(e) {
        e.preventDefault();
        exitConfig();
    });
});

// ============ Load Configuration ============
function loadConfig() {
    console.log('📤 Loading config from ESP32...');
    
    fetch('/api/config')
        .then(response => {
            if (!response.ok) {
                throw new Error(`HTTP error! status: ${response.status}`);
            }
            return response.json();
        })
        .then(data => {
            console.log('📥 Received config:', data);
            configData = data;
            
            // Populate form fields
            document.getElementById('deviceName').value = data.deviceName || '';
            
            // Device ID is read-only - display only
            const deviceIdField = document.getElementById('deviceId');
            deviceIdField.value = data.deviceId || '';
            deviceIdField.readOnly = true;  // Make it read-only
            deviceIdField.style.backgroundColor = '#f0f0f0';  // Gray background
            
            // Populate variable fields
            document.getElementById('var1').value = data.i_value || '';
            document.getElementById('var2').value = data.d_value || '';
            document.getElementById('var3').value = data.tf_val || '';
            
            // Update status display
            updateStatusDisplay(data);
            
            console.log('✅ Form populated with config');
        })
        .catch(error => {
            console.error('❌ Error loading config:', error);
            showNotification('Failed to load configuration', 'error');
        });
}

// ============ Save Configuration ============
function saveConfig() {
    console.log('📝 Saving configuration...');
    
    // Get values from form
    const deviceName = document.getElementById('deviceName').value.trim();
    const var1 = document.getElementById('var1').value.trim();
    const var2 = document.getElementById('var2').value.trim();
    const var3 = document.getElementById('var3').value.trim();
    
    // Validate required fields
    if (!deviceName) {
        showNotification('Device name is required', 'warning');
        return;
    }
    
    // Parse values with validation
    let i_value = parseInt(var1);
    if (isNaN(i_value)) {
        showNotification('Variable 1 must be a number', 'warning');
        return;
    }
    
    let d_value = parseFloat(var2);
    if (isNaN(d_value)) {
        showNotification('Variable 2 must be a number', 'warning');
        return;
    }
    
    // Parse boolean (accepts true/false, yes/no, 1/0)
    let tf_val = false;
    if (var3.toLowerCase() === 'true' || var3.toLowerCase() === 'yes' || var3 === '1') {
        tf_val = true;
    } else if (var3.toLowerCase() === 'false' || var3.toLowerCase() === 'no' || var3 === '0') {
        tf_val = false;
    } else {
        showNotification('Variable 3 must be true/false, yes/no, or 1/0', 'warning');
        return;
    }
    
    // Build config object (NOTE: deviceId is NOT included - it's fixed)
    const config = {
        deviceName: deviceName,
        i_value: i_value,
        d_value: d_value,
        tf_val: tf_val
        // deviceId is NOT sent - it's fixed in firmware
    };
    
    console.log('📦 Sending config:', config);
    
    // Send to ESP32
    fetch('/api/config', {
        method: 'POST',
        headers: {
            'Content-Type': 'application/json',
        },
        body: JSON.stringify(config)
    })
    .then(response => {
        if (!response.ok) {
            throw new Error(`HTTP error! status: ${response.status}`);
        }
        return response.text();
    })
    .then(message => {
        console.log('✅ Server response:', message);
        showNotification('Settings saved! Device restarting...', 'success');
        
        // Disable form while restarting
        document.getElementById('configForm').querySelectorAll('input, button').forEach(el => {
            el.disabled = true;
        });
        
        // Wait for restart and reload
        setTimeout(() => {
            window.location.reload();
        }, 5000);
    })
    .catch(error => {
        console.error('❌ Error saving config:', error);
        showNotification('Failed to save settings', 'error');
    });
}

// ============ Update System Status ============
function updateStatus() {
    fetch('/api/config')
        .then(response => response.json())
        .then(data => {
            updateStatusDisplay(data);
        })
        .catch(error => {
            console.error('❌ Status update failed:', error);
        });
}

function updateStatusDisplay(data) {
    // Format uptime
    const uptime = data.uptime || 0;
    const hours = Math.floor(uptime / 3600);
    const minutes = Math.floor((uptime % 3600) / 60);
    const seconds = uptime % 60;
    
    // Pad with leading zeros
    const hoursStr = hours.toString().padStart(2, '0');
    const minutesStr = minutes.toString().padStart(2, '0');
    const secondsStr = seconds.toString().padStart(2, '0');
    
    document.getElementById('uptime').textContent = 
        `${hoursStr}:${minutesStr}:${secondsStr}`;
    
    // Format free heap memory
    const freeHeapKB = (data.freeHeap || 0) / 1024;
    document.getElementById('freeHeap').textContent = 
        freeHeapKB.toFixed(1) + ' KB';
    
    // Update title with device name
    if (data.deviceName) {
        document.title = data.deviceName + ' - Config';
    }
}

// ============ OTA Firmware Update ============
function uploadFirmware() {
    const fileInput = document.getElementById('firmwareFile');
    const file = fileInput.files[0];
    
    if (!file) {
        showNotification('Please select a firmware file', 'warning');
        return;
    }
    
    // Check if it's a .bin file
    if (!file.name.toLowerCase().endsWith('.bin')) {
        showNotification('Please select a .bin firmware file', 'warning');
        return;
    }
    
    console.log('📦 Starting firmware upload:', file.name, file.size, 'bytes');
    
    const formData = new FormData();
    formData.append('firmware', file);
    
    const xhr = new XMLHttpRequest();
    
    // Upload progress
    xhr.upload.addEventListener('progress', function(e) {
        if (e.lengthComputable) {
            const percent = (e.loaded / e.total) * 100;
            showProgress(percent);
            console.log(`⏫ Upload progress: ${percent.toFixed(1)}%`);
        }
    });
    
    // Upload complete
    xhr.addEventListener('load', function() {
        if (xhr.status === 200) {
            console.log('✅ Upload complete, device updating...');
            showNotification('Update successful! Device rebooting...', 'success');
            hideProgress();
            
            // Reload after delay
            setTimeout(() => {
                window.location.reload();
            }, 10000);
        } else {
            console.error('❌ Upload failed:', xhr.status, xhr.statusText);
            showNotification('Update failed!', 'error');
            hideProgress();
        }
    });
    
    // Upload error
    xhr.addEventListener('error', function() {
        console.error('❌ Upload error');
        showNotification('Update failed!', 'error');
        hideProgress();
    });
    
    xhr.open('POST', '/update', true);
    xhr.send(formData);
}

// ============ Progress Bar ============
function showProgress(percent) {
    const progressBar = document.getElementById('progress');
    const progressFill = document.getElementById('progressFill');
    
    progressBar.style.display = 'block';
    progressFill.style.width = percent + '%';
    progressFill.textContent = Math.round(percent) + '%';
}

function hideProgress() {
    const progressBar = document.getElementById('progress');
    progressBar.style.display = 'none';
    document.getElementById('progressFill').style.width = '0%';
}

// ============ Device Control ============
function restartDevice() {
    if (confirm('⚠️ Restart device?\nAny unsaved changes will be lost.')) {
        console.log('🔄 Restarting device...');
        
        fetch('/api/restart', { method: 'POST' })
            .then(response => response.text())
            .then(message => {
                showNotification('Device restarting...', 'info');
                
                // Clear interval and reload after delay
                clearInterval(updateInterval);
                setTimeout(() => {
                    window.location.reload();
                }, 5000);
            })
            .catch(error => {
                console.error('❌ Restart failed:', error);
            });
    }
}

function exitConfig() {
    if (confirm('⚠️ Exit configuration mode?\nDevice will continue with current settings.')) {
        console.log('🚪 Exiting config mode...');
        
        fetch('/api/exit', { method: 'POST' })
            .then(response => response.text())
            .then(message => {
                showNotification('Exiting configuration mode...', 'info');
                
                // Clear interval
                clearInterval(updateInterval);
                
                // Disable all controls
                document.querySelectorAll('button, input').forEach(el => {
                    el.disabled = true;
                });
            })
            .catch(error => {
                console.error('❌ Exit failed:', error);
            });
    }
}

// ============ Notification System ============
function showNotification(message, type = 'info') {
    // Remove existing notifications
    document.querySelectorAll('.notification').forEach(n => n.remove());
    
    const notification = document.createElement('div');
    notification.className = `notification ${type}`;
    notification.textContent = message;
    
    const colors = {
        success: '#06d6a0',
        error: '#ef476f',
        warning: '#ffb703',
        info: '#4361ee'
    };
    
    const icons = {
        success: '✅',
        error: '❌',
        warning: '⚠️',
        info: 'ℹ️'
    };
    
    notification.style.cssText = `
        position: fixed;
        top: 20px;
        right: 20px;
        padding: 15px 25px;
        border-radius: 12px;
        background: ${colors[type]};
        color: white;
        font-weight: 500;
        z-index: 1000;
        animation: slideIn 0.3s ease;
        box-shadow: 0 5px 20px rgba(0,0,0,0.2);
        display: flex;
        align-items: center;
        gap: 10px;
        max-width: 300px;
    `;
    
    notification.innerHTML = `${icons[type]} ${message}`;
    
    document.body.appendChild(notification);
    
    // Auto-remove after delay
    setTimeout(() => {
        notification.style.animation = 'slideOut 0.3s ease';
        setTimeout(() => notification.remove(), 300);
    }, 4000);
}

// ============ Add Animation Styles ============
const style = document.createElement('style');
style.textContent = `
    @keyframes slideIn {
        from {
            transform: translateX(100%);
            opacity: 0;
        }
        to {
            transform: translateX(0);
            opacity: 1;
        }
    }
    
    @keyframes slideOut {
        from {
            transform: translateX(0);
            opacity: 1;
        }
        to {
            transform: translateX(100%);
            opacity: 0;
        }
    }
    
    /* Additional styling for read-only field */
    input[readonly] {
        background-color: #f5f5f5;
        cursor: not-allowed;
        color: #666;
    }
    
    /* Disabled state styling */
    button:disabled, input:disabled {
        opacity: 0.6;
        cursor: not-allowed;
    }
`;
document.head.appendChild(style);